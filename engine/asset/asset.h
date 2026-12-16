#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace spark::asset {

// Sentinel for optional indices into Model arrays.
inline constexpr uint32_t kInvalidIndex = UINT32_MAX;

// glTF sampler: filtering and wrapping parameters.
struct Sampler
{
    enum class Filter : uint32_t
    {
        Nearest              = 9728,
        Linear               = 9729,
        NearestMipmapNearest = 9984,
        LinearMipmapNearest  = 9985,
        NearestMipmapLinear  = 9986,
        LinearMipmapLinear   = 9987,
    };
    enum class Wrap : uint32_t
    {
        ClampToEdge    = 33071,
        MirroredRepeat = 33648,
        Repeat         = 10497,
    };

    Filter magFilter = Filter::Linear;
    Filter minFilter = Filter::LinearMipmapLinear;
    Wrap   wrapS     = Wrap::Repeat;
    Wrap   wrapT     = Wrap::Repeat;
};

// Decoded image: tightly packed 8-bit RGBA, top-to-bottom rows.
struct Image
{
    uint32_t             width  = 0;
    uint32_t             height = 0;
    std::vector<uint8_t> pixels;
};

// glTF texture: binds an image to a sampler.
struct Texture
{
    uint32_t image   = kInvalidIndex;
    uint32_t sampler = kInvalidIndex;  // kInvalidIndex uses the glTF default sampler.
};

struct TextureInfo
{
    uint32_t texture  = kInvalidIndex;
    uint8_t  texCoord = 0;
};

struct NormalTextureInfo : TextureInfo
{
    float scale = 1.0F;
};

struct OcclusionTextureInfo : TextureInfo
{
    float strength = 1.0F;
};

// glTF metallic-roughness material model.
struct PBRMetallicRoughness
{
    glm::vec4   baseColorFactor{1.0F};
    TextureInfo baseColorTexture;
    float       metallicFactor  = 1.0F;
    float       roughnessFactor = 1.0F;
    TextureInfo metallicRoughnessTexture;
};

enum class AlphaMode : uint8_t
{
    Opaque,
    Mask,
    Blend,
};

struct Material
{
    std::string          name;
    PBRMetallicRoughness pbrMetallicRoughness;
    NormalTextureInfo    normalTexture;
    OcclusionTextureInfo occlusionTexture;
    TextureInfo          emissiveTexture;
    glm::vec3            emissiveFactor{0.0F};
    AlphaMode            alphaMode   = AlphaMode::Opaque;
    float                alphaCutoff = 0.5F;
    bool                 doubleSided = false;
};

struct Vertex
{
    glm::vec3 position{0.0F};
    glm::vec3 normal{0.0F, 1.0F, 0.0F};
    glm::vec2 uv{0.0F};
};

// A glTF mesh primitive, stored as a range inside the parent Mesh arrays.
struct Primitive
{
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    uint32_t material   = kInvalidIndex;
};

struct Mesh
{
    std::string            name;
    std::vector<Vertex>    vertices;
    std::vector<uint32_t>  indices;
    std::vector<Primitive> primitives;
};

struct Node
{
    std::string           name;
    uint32_t              mesh = kInvalidIndex;
    std::vector<uint32_t> children;
    glm::vec3             translation{0.0F};
    glm::quat             rotation{1.0F, 0.0F, 0.0F, 0.0F};  // w, x, y, z
    glm::vec3             scale{1.0F};
};

struct Scene
{
    std::string           name;
    std::vector<uint32_t> roots;
};

struct Model
{
    std::vector<Scene>    scenes;
    uint32_t              defaultScene = kInvalidIndex;
    std::vector<Node>     nodes;
    std::vector<Mesh>     meshes;
    std::vector<Material> materials;
    std::vector<Texture>  textures;
    std::vector<Image>    images;
    std::vector<Sampler>  samplers;
};

// Paths are logical paths read through the registered utils::IFileSystem.
// On failure they return false without touching `out`; `error` is optional.
bool LoadImage(const char* path, Image& out, std::string* error = nullptr);
bool LoadModel(const char* path, Model& out, std::string* error = nullptr);

}  // namespace spark::asset
