#include "render_system.h"

#include <limits>
#include <type_traits>
#include <utility>

#include "base/log.h"
#include "scene/mesh_storage.h"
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

bool ValidateSubMeshes(const MeshCreateInfo& info, std::span<const SubMesh> segments)
{
    for(const auto& segment : segments)
    {
        if(segment.indexCount == 0 || segment.indexCount % 3 != 0 || segment.firstIndex > info.indices.size()
           || segment.indexCount > info.indices.size() - segment.firstIndex)
        {
            SPARK_LOG_ERROR("Invalid Mesh index range: first {}, count {}.", segment.firstIndex, segment.indexCount);
            return false;
        }

        for(const uint32_t index : info.indices.subspan(segment.firstIndex, segment.indexCount))
        {
            const int64_t vertex = int64_t(index) + segment.vertexOffset;
            if(vertex < 0 || vertex >= static_cast<int64_t>(info.vertices.size()))
            {
                SPARK_LOG_ERROR("Mesh index {} with vertex offset {} is out of bounds.", index, segment.vertexOffset);
                return false;
            }
        }
    }
    return true;
}

}  // namespace

MeshHandle RenderSystem::CreateMesh(const MeshCreateInfo& info)
{
    std::vector<MeshHandle> batch;
    if(!UploadBatch({&info, 1}, batch))
        return {};
    return std::move(batch.front());
}

bool RenderSystem::PrepareResources(const scene::MeshStorage& storage)
{
    if(!m_device || m_failedStaging || (m_sourceStorage && m_sourceStorage != &storage)
       || storage.GetMeshCount() < m_meshes.size())
        return false;
    m_sourceStorage = &storage;
    if(m_meshes.size() == storage.GetMeshCount())
        return true;
    constexpr uint64_t budget = 32ull * 1024 * 1024;
    m_meshes.reserve(storage.GetMeshCount());
    std::vector<MeshCreateInfo> infos;
    std::vector<MeshHandle>     batch;
    while(m_meshes.size() < storage.GetMeshCount())
    {
        infos.clear();
        batch.clear();
        uint64_t bytes = 0;
        for(auto i = uint32_t(m_meshes.size()); i < storage.GetMeshCount(); ++i)
        {
            const auto&    mesh = storage.GetMesh({i});
            const uint64_t size =
                uint64_t(mesh.vertices.size()) * sizeof(Vertex) + uint64_t(mesh.indices.size()) * sizeof(uint32_t);
            if(!infos.empty() && bytes + size > budget)
                break;
            infos.push_back({mesh.vertices, mesh.indices, mesh.subMeshes});
            bytes += size;
        }
        if(!UploadBatch(infos, batch))
            return false;
        for(auto& mesh : batch)
            m_meshes.push_back(std::move(mesh));
    }
    return true;
}

bool RenderSystem::UploadBatch(std::span<const MeshCreateInfo> infos, std::vector<MeshHandle>& batch)
{
    if(!m_device || m_failedStaging || infos.empty())
        return false;
    VkDeviceSize total = 0;
    batch.reserve(infos.size());
    for(const auto& info : infos)
    {
        if(!CanUpload(info.vertices) || !CanUpload(info.indices))
            return false;
        const SubMesh full{0, uint32_t(info.indices.size()), 0, 0};
        const auto    segments = info.subMeshes.empty() ? std::span{&full, 1} : info.subMeshes;
        if(!ValidateSubMeshes(info, segments))
            return false;
        const auto maxSize = std::numeric_limits<size_t>::max();
        if(info.vertices.size_bytes() > maxSize - total || info.indices.size_bytes() > maxSize - total - info.vertices.size_bytes())
            return false;
        total += info.vertices.size_bytes() + info.indices.size_bytes();
        MeshHandle mesh(new Mesh);
        mesh->m_subMeshes.assign(segments.begin(), segments.end());
        batch.push_back(std::move(mesh));
    }
    auto staging = m_device->CreateBuffer({total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    if(!staging)
        return false;
    VkDeviceSize offset = 0;
    for(size_t i = 0; i < infos.size(); ++i)
    {
        auto&      mesh     = *batch[i];
        const auto vertices = std::as_bytes(infos[i].vertices);
        const auto indices  = std::as_bytes(infos[i].indices);
        if(!staging->WriteHostData(offset, vertices) || !staging->WriteHostData(offset + vertices.size(), indices))
            return false;
        offset += vertices.size() + indices.size();
        mesh.m_vertexBuffer = m_device->CreateBuffer({vertices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                                      rhi::BufferMemoryType::DeviceLocal});
        mesh.m_indexBuffer = m_device->CreateBuffer({indices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                                     rhi::BufferMemoryType::DeviceLocal});
        if(!mesh.m_vertexBuffer || !mesh.m_indexBuffer)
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
    for(const auto& mesh : batch)
        if(!copy(mesh->GetVertexBuffer(), VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT) || !copy(mesh->GetIndexBuffer(), VK_ACCESS_INDEX_READ_BIT))
            return false;

    rhi::FenceHandle done;
    if(!m_device->Submit(cmd, &done) || !done || !done->WaitFence())
    {
        SPARK_LOG_ERROR("Mesh batch submission or wait failed.");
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
