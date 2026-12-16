#include "renderer.h"

#include <limits>
#include <type_traits>
#include <utility>

#include "base/log.h"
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

MeshHandle Renderer::CreateMesh(const MeshCreateInfo& info)
{
    if(!m_device || m_failedMesh)
    {
        SPARK_LOG_ERROR("Renderer is unavailable for Mesh upload.");
        return {};
    }
    if(!CanUpload(info.vertices) || !CanUpload(info.indices))
    {
        SPARK_LOG_ERROR("Mesh vertex or index data is empty or too large.");
        return {};
    }

    const SubMesh fullMesh{0, static_cast<uint32_t>(info.indices.size()), 0, 0};
    const auto    segments = info.subMeshes.empty() ? std::span{&fullMesh, 1} : info.subMeshes;
    if(!ValidateSubMeshes(info, segments))
        return {};

    const auto vertices = std::as_bytes(info.vertices);
    const auto indices  = std::as_bytes(info.indices);
    if(indices.size() > std::numeric_limits<size_t>::max() - vertices.size()
       || indices.size() > std::numeric_limits<VkDeviceSize>::max() - vertices.size())
    {
        SPARK_LOG_ERROR("Mesh staging data is too large.");
        return {};
    }

    const VkDeviceSize indexOffset = vertices.size();
    auto               staging     = m_device->CreateBuffer(
        {indexOffset + indices.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    if(!staging || !staging->WriteHostData(0, vertices) || !staging->WriteHostData(indexOffset, indices))
    {
        SPARK_LOG_ERROR("Failed to prepare Mesh staging data.");
        return {};
    }

    MeshHandle mesh(new Mesh);
    mesh->m_subMeshes.assign(segments.begin(), segments.end());
    mesh->m_vertexBuffer = m_device->CreateBuffer({vertices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                                   rhi::BufferMemoryType::DeviceLocal});
    mesh->m_indexBuffer = m_device->CreateBuffer({indices.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                                  rhi::BufferMemoryType::DeviceLocal});
    if(!mesh->m_vertexBuffer || !mesh->m_indexBuffer)
    {
        SPARK_LOG_ERROR("Failed to create Mesh geometry buffers.");
        return {};
    }

    auto cmd = m_device->AllocateCommandBuffer();
    if(!cmd || !cmd->CopyBuffer(*staging, mesh->GetVertexBuffer(), 0, 0, vertices.size())
       || !cmd->CopyBuffer(*staging, mesh->GetIndexBuffer(), indexOffset, 0, indices.size())
       || !cmd->BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                              VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, mesh->GetVertexBuffer(), 0, VK_WHOLE_SIZE)
       || !cmd->BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                              VK_ACCESS_INDEX_READ_BIT, mesh->GetIndexBuffer(), 0, VK_WHOLE_SIZE))
    {
        SPARK_LOG_ERROR("Failed to record Mesh upload.");
        return {};
    }

    rhi::FenceHandle done;
    if(!m_device->Submit(cmd, &done) || !done || !done->WaitFence())
    {
        SPARK_LOG_ERROR("Mesh upload submission or wait failed.");
        if(!cmd)
        {
            m_failedStaging = std::move(staging);
            m_failedMesh    = std::move(mesh);
        }
        return {};
    }

    return mesh;
}

}  // namespace spark::render
