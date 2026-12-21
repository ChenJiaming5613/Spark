#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "rhi/buffer.h"
#include "scene/resource_data.h"

namespace spark::render {

enum class VertexAttribute : uint8_t
{
    Position = 0,
    Normal   = 1,
    Tangent  = 2,
    TexCoord = 3,
    Color    = 4,
    Count    = 5,
};

inline constexpr size_t VertexAttributeCount = static_cast<size_t>(VertexAttribute::Count);

[[nodiscard]] constexpr uint32_t VertexAttributeBit(VertexAttribute attribute)
{
    return 1U << static_cast<uint32_t>(attribute);
}

struct GeometryCreateInfo
{
    std::span<const math::vec3> positions;
    std::span<const math::vec3> normals;
    std::span<const math::vec4> tangents;
    std::span<const math::vec2> texCoords;
    std::span<const math::vec4> colors;
    std::span<const uint32_t>   indices;
};

class GeometryGpu : public IntrusivePtrEnabled<GeometryGpu>
{
public:
    ~GeometryGpu() = default;
    [[nodiscard]] const rhi::Buffer& GetVertexBuffer() const { return *m_vertexBuffer; }
    [[nodiscard]] const rhi::Buffer& GetIndexBuffer() const { return *m_indexBuffer; }
    [[nodiscard]] VkIndexType        GetIndexType() const { return VK_INDEX_TYPE_UINT32; }
    [[nodiscard]] uint32_t           GetAttributeMask() const { return m_attributeMask; }
    [[nodiscard]] bool               HasAttribute(VertexAttribute attribute) const
    {
        return (m_attributeMask & VertexAttributeBit(attribute)) != 0;
    }
    [[nodiscard]] VkDeviceSize GetAttributeOffset(VertexAttribute attribute) const
    {
        return m_attributeOffsets[static_cast<size_t>(attribute)];
    }

private:
    friend class RenderSystem;
    GeometryGpu() = default;

    rhi::BufferHandle                              m_vertexBuffer;
    rhi::BufferHandle                              m_indexBuffer;
    uint32_t                                       m_attributeMask = 0;
    std::array<VkDeviceSize, VertexAttributeCount> m_attributeOffsets{};
};

using GeometryGpuHandle = IntrusivePtr<GeometryGpu>;

}  // namespace spark::render
