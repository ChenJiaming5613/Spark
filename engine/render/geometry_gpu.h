#pragma once

#include <span>

#include "rhi/buffer.h"
#include "scene/resource_data.h"

namespace spark::render {

using scene::Vertex;

struct GeometryCreateInfo
{
    std::span<const Vertex>   vertices;
    std::span<const uint32_t> indices;
};

class GeometryGpu : public IntrusivePtrEnabled<GeometryGpu>
{
public:
    ~GeometryGpu() = default;
    [[nodiscard]] const rhi::Buffer& GetVertexBuffer() const { return *m_vertexBuffer; }
    [[nodiscard]] const rhi::Buffer& GetIndexBuffer() const { return *m_indexBuffer; }
    [[nodiscard]] VkIndexType        GetIndexType() const { return VK_INDEX_TYPE_UINT32; }

private:
    friend class RenderSystem;
    GeometryGpu() = default;

    rhi::BufferHandle m_vertexBuffer;
    rhi::BufferHandle m_indexBuffer;
};

using GeometryGpuHandle = IntrusivePtr<GeometryGpu>;

}  // namespace spark::render
