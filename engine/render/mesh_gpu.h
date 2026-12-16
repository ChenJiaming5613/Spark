#pragma once

#include <span>
#include <vector>

#include "rhi/buffer.h"
#include "vertex.h"

namespace spark::render {

struct MeshCreateInfo
{
    std::span<const Vertex>   vertices;
    std::span<const uint32_t> indices;
    std::span<const SubMesh>  subMeshes;
};

class MeshGpu : public IntrusivePtrEnabled<MeshGpu>
{
public:
    ~MeshGpu() = default;
    [[nodiscard]] const rhi::Buffer&       GetVertexBuffer() const { return *m_vertexBuffer; }
    [[nodiscard]] const rhi::Buffer&       GetIndexBuffer() const { return *m_indexBuffer; }
    [[nodiscard]] VkIndexType              GetIndexType() const { return VK_INDEX_TYPE_UINT32; }
    [[nodiscard]] std::span<const SubMesh> GetSubMeshes() const { return m_subMeshes; }

private:
    friend class RenderSystem;
    MeshGpu() = default;

    rhi::BufferHandle    m_vertexBuffer;
    rhi::BufferHandle    m_indexBuffer;
    std::vector<SubMesh> m_subMeshes;
};

using MeshGpuHandle = IntrusivePtr<MeshGpu>;

}  // namespace spark::render
