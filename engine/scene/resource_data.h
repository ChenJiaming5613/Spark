#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "math/math.h"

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

struct SamplerID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const SamplerID&) const = default;
};

struct MaterialID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const MaterialID&) const = default;
};

struct AABB
{
    math::vec3 min{0.F};
    math::vec3 max{0.F};
};

struct GeometryData
{
    std::string             name;
    std::vector<math::vec3> positions;
    std::vector<math::vec3> normals;
    std::vector<math::vec4> tangents;
    std::vector<math::vec2> texCoords;
    std::vector<math::vec4> colors;
    std::vector<uint32_t>   indices;
    uint32_t                vertexCount = 0;
    uint32_t                indexCount  = 0;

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

enum class TextureFormat : uint8_t
{
    RGBA8,  // 1x1 block, 4 bytes
    BC1,    // 4x4 block, 8 bytes
    BC3,    // 4x4 block, 16 bytes
    BC4,    // 4x4 block, 8 bytes (Linear only)
    BC5,    // 4x4 block, 16 bytes (Linear only)
    BC7,    // 4x4 block, 16 bytes
};

[[nodiscard]] bool     IsCompressedTextureFormat(TextureFormat format);
[[nodiscard]] uint32_t CalcMaxTextureMipLevels(uint32_t width, uint32_t height);
[[nodiscard]] size_t   CalcTextureMipByteSize(uint32_t width, uint32_t height, uint32_t mipLevel, TextureFormat format);
[[nodiscard]] size_t CalcTextureTotalByteSize(uint32_t width, uint32_t height, uint32_t mipLevels, TextureFormat format);

enum class TextureFilter : uint8_t
{
    Nearest,
    Linear
};

enum class TextureMipmapMode : uint8_t
{
    None,
    Nearest,
    Linear
};

enum class TextureWrapMode : uint8_t
{
    Repeat,
    MirroredRepeat,
    ClampToEdge
};

enum class AlphaMode : uint8_t
{
    Opaque,
    Mask,
    Blend
};

struct SamplerData
{
    std::string       name;
    TextureFilter     magFilter  = TextureFilter::Linear;
    TextureFilter     minFilter  = TextureFilter::Linear;
    TextureMipmapMode mipmapMode = TextureMipmapMode::Linear;
    TextureWrapMode   wrapU      = TextureWrapMode::Repeat;
    TextureWrapMode   wrapV      = TextureWrapMode::Repeat;

    [[nodiscard]] bool IsValid() const;
    bool               operator==(const SamplerData&) const = default;
};

struct MaterialData
{
    std::string name;

    math::vec4 baseColorFactor{1.F};
    math::vec3 emissiveFactor{0.F};
    float      metallicFactor    = 1.F;
    float      roughnessFactor   = 1.F;
    float      normalScale       = 1.F;
    float      occlusionStrength = 1.F;

    TextureID baseColorTexture;
    TextureID metallicRoughnessTexture;
    TextureID normalTexture;
    TextureID occlusionTexture;
    TextureID emissiveTexture;

    SamplerID baseColorSampler;
    SamplerID metallicRoughnessSampler;
    SamplerID normalSampler;
    SamplerID occlusionSampler;
    SamplerID emissiveSampler;

    AlphaMode alphaMode   = AlphaMode::Opaque;
    float     alphaCutoff = 0.5F;

    static constexpr std::array textures{&MaterialData::baseColorTexture, &MaterialData::metallicRoughnessTexture,
                                         &MaterialData::normalTexture, &MaterialData::occlusionTexture,
                                         &MaterialData::emissiveTexture};
    static constexpr std::array samplers{&MaterialData::baseColorSampler, &MaterialData::metallicRoughnessSampler,
                                         &MaterialData::normalSampler, &MaterialData::occlusionSampler,
                                         &MaterialData::emissiveSampler};
    static constexpr std::array textureColorSpaces{TextureColorSpace::SRGB, TextureColorSpace::Linear, TextureColorSpace::Linear,
                                                   TextureColorSpace::Linear, TextureColorSpace::SRGB};

    // Checks the CPU payload. Cross-resource references are validated in context.
    [[nodiscard]] bool IsValid() const;
};

// Tightly packed mip 0..mipLevels-1 in source row/block order. Pixels may be released after upload.
struct TextureData
{
    std::string          name;
    uint32_t             width  = 0;
    uint32_t             height = 0;
    std::vector<uint8_t> pixels;
    TextureColorSpace    colorSpace = TextureColorSpace::SRGB;
    uint32_t             mipLevels  = 1;
    TextureFormat        format     = TextureFormat::RGBA8;

    // Checks the CPU payload. Cross-resource references are validated in context.
    [[nodiscard]] bool IsValid() const;
};

}  // namespace spark::scene
