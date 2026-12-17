#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace spark::scene {

inline constexpr uint32_t InvalidIndex = UINT32_MAX;

struct GeometryID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const GeometryID&) const = default;
};

struct MeshID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const MeshID&) const = default;
};

struct TextureID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const TextureID&) const = default;
};

struct MaterialID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const MaterialID&) const = default;
};

struct Vertex
{
    glm::vec3 position{0.F};
    glm::vec3 normal{0.F, 1.F, 0.F};
    glm::vec4 tangent{1.F, 0.F, 0.F, 1.F};
    glm::vec2 texCoord{0.F};
    glm::vec4 color{1.F};
};

struct AABB
{
    glm::vec3 min{0.F};
    glm::vec3 max{0.F};
};

struct GeometryData
{
    std::string           name;
    std::vector<Vertex>   vertices;
    std::vector<uint32_t> indices;
    uint32_t              vertexCount = 0;
    uint32_t              indexCount  = 0;

    [[nodiscard]] bool IsValid() const;
};

// One indexed draw. Offsets are in elements, relative to the shared geometry.
struct MeshData
{
    std::string name;
    GeometryID  geometry;
    uint32_t    firstIndex   = 0;
    uint32_t    indexCount   = 0;
    int32_t     vertexOffset = 0;
    AABB        bounds;

    [[nodiscard]] bool IsValid(const GeometryData& source) const;
};

enum class TextureColorSpace : uint8_t
{
    Linear,
    SRGB
};

struct MaterialData
{
    std::string name;
    glm::vec4   baseColorFactor{1.F};
    TextureID   baseColorTexture;
    glm::vec3   emissiveFactor{0.F};
    float       metallicFactor    = 1.F;
    float       roughnessFactor   = 1.F;
    float       normalScale       = 1.F;
    float       occlusionStrength = 1.F;
    TextureID   metallicRoughnessTexture, normalTexture, occlusionTexture, emissiveTexture;

    static constexpr std::array textures{&MaterialData::baseColorTexture, &MaterialData::metallicRoughnessTexture,
                                         &MaterialData::normalTexture, &MaterialData::occlusionTexture,
                                         &MaterialData::emissiveTexture};
    static constexpr std::array textureColorSpaces{TextureColorSpace::SRGB, TextureColorSpace::Linear, TextureColorSpace::Linear,
                                                   TextureColorSpace::Linear, TextureColorSpace::SRGB};

    // Checks the CPU payload. Cross-resource references are validated in context.
    [[nodiscard]] bool IsValid() const;
};

// Tightly packed RGBA8, in source row order. Pixels may be released after upload.
struct TextureData
{
    std::string          name;
    uint32_t             width  = 0;
    uint32_t             height = 0;
    std::vector<uint8_t> pixels;
    TextureColorSpace    colorSpace = TextureColorSpace::SRGB;

    // Checks the CPU payload. Cross-resource references are validated in context.
    [[nodiscard]] bool IsValid() const;
};

}  // namespace spark::scene
