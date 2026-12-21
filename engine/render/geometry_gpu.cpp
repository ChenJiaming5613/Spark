#include "render_system.h"

#include <array>
#include <limits>
#include <utility>

#include "base/log.h"
#include "scene/resource_storage.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "rhi/fence.h"

namespace spark::render {
namespace {

constexpr VkDeviceSize kStreamAlignment = 16;

[[nodiscard]] bool AlignUp16(VkDeviceSize value, VkDeviceSize& aligned)
{
    if(value > std::numeric_limits<VkDeviceSize>::max() - (kStreamAlignment - 1))
        return false;
    aligned = (value + (kStreamAlignment - 1)) & ~(kStreamAlignment - 1);
    return true;
}

template <typename T>
bool CanUploadNonEmpty(std::span<const T> data)
{
    return !data.empty() && data.size() <= UINT32_MAX && data.size() <= std::numeric_limits<size_t>::max() / sizeof(T)
           && data.size() <= std::numeric_limits<VkDeviceSize>::max() / sizeof(T);
}

struct PackedGeometryLayout
{
    uint32_t                                                     attributeMask = 0;
    std::array<VkDeviceSize, VertexAttributeCount>               attributeOffsets{};
    std::array<std::span<const std::byte>, VertexAttributeCount> attributeBytes{};
    VkDeviceSize                                                 vertexBufferSize = 0;
    VkDeviceSize                                                 indexBufferSize  = 0;
};

bool ComputeLayout(const GeometryCreateInfo& info, PackedGeometryLayout& out)
{
    out = {};
    if(!CanUploadNonEmpty(info.positions) || !CanUploadNonEmpty(info.indices))
        return false;

    const size_t vertexCount = info.positions.size();
    const auto   addStream   = [&]<typename T>(VertexAttribute attr, std::span<const T> data, bool required) {
        if(data.empty())
            return !required;
        if(data.size() != vertexCount || data.size() > std::numeric_limits<size_t>::max() / sizeof(T)
           || data.size() > std::numeric_limits<VkDeviceSize>::max() / sizeof(T))
            return false;

        VkDeviceSize offset = 0;
        if(!AlignUp16(out.vertexBufferSize, offset))
            return false;
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(data.size_bytes());
        if(bytes > std::numeric_limits<VkDeviceSize>::max() - offset)
            return false;

        const size_t index = static_cast<size_t>(attr);
        out.attributeMask |= VertexAttributeBit(attr);
        out.attributeOffsets[index] = offset;
        out.attributeBytes[index]   = std::as_bytes(data);
        out.vertexBufferSize        = offset + bytes;
        return true;
    };

    if(!addStream(VertexAttribute::Position, info.positions, true) || !addStream(VertexAttribute::Normal, info.normals, false)
       || !addStream(VertexAttribute::Tangent, info.tangents, false)
       || !addStream(VertexAttribute::TexCoord, info.texCoords, false) || !addStream(VertexAttribute::Color, info.colors, false))
        return false;

    out.indexBufferSize = static_cast<VkDeviceSize>(info.indices.size_bytes());
    return true;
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
            const auto&              geometry = *storage.GetGeometry({i});
            const GeometryCreateInfo info{
                .positions = geometry.positions,
                .normals   = geometry.normals,
                .tangents  = geometry.tangents,
                .texCoords = geometry.texCoords,
                .colors    = geometry.colors,
                .indices   = geometry.indices,
            };
            PackedGeometryLayout layout;
            if(!ComputeLayout(info, layout))
                return false;
            const uint64_t size = layout.vertexBufferSize + layout.indexBufferSize;
            if(!infos.empty() && bytes + size > budget)
                break;
            infos.push_back(info);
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

    std::vector<PackedGeometryLayout> layouts(infos.size());
    VkDeviceSize                      total = 0;
    batch.reserve(infos.size());
    const auto maxSize = std::numeric_limits<size_t>::max();
    for(size_t i = 0; i < infos.size(); ++i)
    {
        if(!ComputeLayout(infos[i], layouts[i]))
            return false;
        const auto& layout = layouts[i];
        if(layout.vertexBufferSize > maxSize - total || layout.indexBufferSize > maxSize - total - layout.vertexBufferSize)
            return false;
        total += layout.vertexBufferSize + layout.indexBufferSize;
        GeometryGpuHandle geometry(new GeometryGpu);
        geometry->m_attributeMask    = layout.attributeMask;
        geometry->m_attributeOffsets = layout.attributeOffsets;
        batch.push_back(std::move(geometry));
    }

    auto staging = m_device->CreateBuffer({total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    if(!staging)
        return false;

    VkDeviceSize offset = 0;
    for(size_t i = 0; i < infos.size(); ++i)
    {
        auto&       geometry = *batch[i];
        const auto& layout   = layouts[i];
        for(size_t attr = 0; attr < VertexAttributeCount; ++attr)
        {
            if(!layout.attributeBytes[attr].empty()
               && !staging->WriteHostData(offset + layout.attributeOffsets[attr], layout.attributeBytes[attr]))
                return false;
        }
        const auto indices = std::as_bytes(infos[i].indices);
        if(!staging->WriteHostData(offset + layout.vertexBufferSize, indices))
            return false;
        offset += layout.vertexBufferSize + layout.indexBufferSize;

        geometry.m_vertexBuffer =
            m_device->CreateBuffer({layout.vertexBufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                    rhi::BufferMemoryType::DeviceLocal});
        geometry.m_indexBuffer =
            m_device->CreateBuffer({layout.indexBufferSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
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
