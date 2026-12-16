#pragma once

#include <span>
#include <vector>

#include "rhi/buffer.h"
#include "vertex.h"

namespace spark::render {

struct SubMesh
{
    uint32_t firstIndex   = 0;
    uint32_t indexCount   = 0;
    int32_t  vertexOffset = 0;
    uint32_t materialSlot = 0;
};

struct MeshCreateInfo
{
    std::span<const Vertex>   vertices;
    std::span<const uint32_t> indices;
    std::span<const SubMesh>  subMeshes;
};

class Mesh : public IntrusivePtrEnabled<Mesh>
{
public:
    ~Mesh() = default;
    [[nodiscard]] const rhi::Buffer&       GetVertexBuffer() const { return *m_vertexBuffer; }
    [[nodiscard]] const rhi::Buffer&       GetIndexBuffer() const { return *m_indexBuffer; }
    [[nodiscard]] VkIndexType              GetIndexType() const { return VK_INDEX_TYPE_UINT32; }
    [[nodiscard]] std::span<const SubMesh> GetSubMeshes() const { return m_subMeshes; }

private:
    friend class Renderer;
    Mesh() = default;

    rhi::BufferHandle    m_vertexBuffer;
    rhi::BufferHandle    m_indexBuffer;
    std::vector<SubMesh> m_subMeshes;
};

using MeshHandle = IntrusivePtr<Mesh>;

}  // namespace spark::render
