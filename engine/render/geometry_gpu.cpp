#include "render_system.h"

#include <limits>
#include <type_traits>
#include <utility>

#include "base/log.h"
#include "scene/resource_storage.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "rhi/fence.h"

namespace spark::render {
namespace {

static_assert(std::is_standard_layout_v<Vertex> && std::is_trivially_copyable_v<Vertex>);
static_assert(sizeof(Vertex) % 4 == 0);

template <typename T>
bool CanUpload(std::span<const T> data)
{
    return !data.empty() && data.size() <= UINT32_MAX && data.size() <= std::numeric_limits<size_t>::max() / sizeof(T)
           && data.size() <= std::numeric_limits<VkDeviceSize>::max() / sizeof(T);
}


}  // namespace

GeometryGpuHandle RenderSystem::CreateGeometry(const GeometryCreateInfo& info)
{
    std::vector<GeometryGpuHandle> batch;
    if(!UploadBatch({&info, 1}, batch))
        return {};
    return std::move(batch.front());
}

bool RenderSystem::UploadGeometries(const scene::ResourceStorage& storage, std::vector<GeometryGpuHandle>& geometries)
{
    constexpr uint64_t budget = 32ull * 1024 * 1024;
    geometries.reserve(storage.GetGeometryCount());
    std::vector<GeometryCreateInfo> infos;
    std::vector<GeometryGpuHandle>  batch;
    while(geometries.size() < storage.GetGeometryCount())
    {
        infos.clear();
        batch.clear();
        uint64_t bytes = 0;
        for(auto i = uint32_t(geometries.size()); i < storage.GetGeometryCount(); ++i)
        {
            const auto&    geometry = *storage.GetGeometry({i});
            const uint64_t size =
                uint64_t(geometry.vertices.size()) * sizeof(Vertex) + uint64_t(geometry.indices.size()) * sizeof(uint32_t);
            if(!infos.empty() && bytes + size > budget)
                break;
            infos.push_back({geometry.vertices, geometry.indices});
            bytes += size;
        }
        if(!UploadBatch(infos, batch))
            return false;
        for(auto& geometry : batch)
            geometries.push_back(std::move(geometry));
    }
    return true;
}

bool RenderSystem::UploadBatch(std::span<const GeometryCreateInfo> infos, std::vector<GeometryGpuHandle>& batch)
{
    if(!m_device || m_failedStaging || infos.empty())
        return false;
    VkDeviceSize total = 0;
    batch.reserve(infos.size());
    for(const auto& info : infos)
    {
        if(!CanUpload(info.vertices) || !CanUpload(info.indices))
            return false;
        const auto maxSize = std::numeric_limits<size_t>::max();
        if(info.vertices.size_bytes() > maxSize - total || info.indices.size_bytes() > maxSize - total - info.vertices.size_bytes())
            return false;
        total += info.vertices.size_bytes() + info.indices.size_bytes();
        GeometryGpuHandle geometry(new GeometryGpu);
        batch.push_back(std::move(geometry));
    }
    auto staging = m_device->CreateBuffer({total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    if(!staging)
        return false;
    VkDeviceSize offset = 0;
    for(size_t i = 0; i < infos.size(); ++i)
    {
        auto&      geometry = *batch[i];
        const auto vertices = std::as_bytes(infos[i].vertices);
        const auto indices  = std::as_bytes(infos[i].indices);
        if(!staging->WriteHostData(offset, vertices) || !staging->WriteHostData(offset + vertices.size(), indices))
            return false;
        offset += vertices.size() + indices.size();
        geometry.m_vertexBuffer =
            m_device->CreateBuffer({vertices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                    rhi::BufferMemoryType::DeviceLocal});
        geometry.m_indexBuffer =
            m_device->CreateBuffer({indices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                    rhi::BufferMemoryType::DeviceLocal});
        if(!geometry.m_vertexBuffer || !geometry.m_indexBuffer)
            return false;
    }
    auto cmd = m_device->AllocateCommandBuffer();
    if(!cmd)
        return false;
    offset    = 0;
    auto copy = [&](const rhi::Buffer& buffer, VkAccessFlags access) {
        if(!cmd->CopyBuffer(*staging, buffer, offset, 0, buffer.GetSize()))
            return false;
        offset += buffer.GetSize();
        return cmd->BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                                  VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, access, buffer, 0, VK_WHOLE_SIZE);
    };
    for(const auto& geometry : batch)
        if(!copy(geometry->GetVertexBuffer(), VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT)
           || !copy(geometry->GetIndexBuffer(), VK_ACCESS_INDEX_READ_BIT))
            return false;

    rhi::FenceHandle done;
    if(!m_device->Submit(cmd, &done) || !done || !done->WaitFence())
    {
        SPARK_LOG_ERROR("Geometry batch submission or wait failed.");
        if(!cmd)
        {
            m_failedStaging = std::move(staging);
            m_failedBatch   = std::move(batch);
        }
        return false;
    }
    return true;
}

}  // namespace spark::render
