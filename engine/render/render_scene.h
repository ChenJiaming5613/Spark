#pragma once
#include "geometry_gpu.h"
#include "scene/scene.h"
#include "rhi/descriptor_set.h"
#include "rhi/image.h"

namespace spark::render {
struct MeshGpu
{
    uint32_t geometryIndex;
    uint32_t firstIndex;
    uint32_t indexCount;
    int32_t  vertexOffset;
};

inline constexpr uint32_t MaxDirectionalLights = 16;

struct alignas(16) MaterialGpu
{
    math::vec4 baseColorFactor;
    math::vec3 emissiveFactor;
    float      metallicFactor;
    float      roughnessFactor;
    float      normalScale;
    float      occlusionStrength;
    uint32_t   flags;
    float      alphaCutoff;
    uint32_t   padding[3]{};
};

struct alignas(16) ViewUniform
{
    math::mat4 viewProjection;
    math::vec4 cameraPosition;
    uint32_t   directionalLightCount;
    float      exposure;
    uint32_t   padding[2]{};
};

struct alignas(16) DirectionalLightGpu
{
    math::vec4 direction;
    math::vec4 radiance;
};

static_assert(sizeof(MaterialGpu) == 64 && offsetof(MaterialGpu, emissiveFactor) == 16 && offsetof(MaterialGpu, metallicFactor) == 28
              && offsetof(MaterialGpu, flags) == 44 && offsetof(MaterialGpu, alphaCutoff) == 48);
static_assert(sizeof(ViewUniform) == 96 && offsetof(ViewUniform, cameraPosition) == 64
              && offsetof(ViewUniform, directionalLightCount) == 80 && offsetof(ViewUniform, exposure) == 84);
static_assert(sizeof(DirectionalLightGpu) == 32 && offsetof(DirectionalLightGpu, radiance) == 16);

struct MaterialBinding
{
    uint32_t                 dynamicOffset;
    rhi::DescriptorSetHandle textureSet;
};

// Borrow the world only while its GPU resources are loaded.
class RenderScene
{
    friend class RenderSystem;
    friend class ForwardLitPass;

public:
    explicit RenderScene(scene::Scene& source);

private:
    scene::Scene&                         m_scene;
    std::vector<GeometryGpuHandle>        m_geometries;
    std::vector<MeshGpu>                  m_meshes;
    std::vector<rhi::ImageHandle>         m_textures;
    rhi::BufferHandle                     m_materialBuffer;
    std::vector<MaterialBinding>          m_materials;  // Last entry is the default material.
    std::vector<rhi::DescriptorSetHandle> m_viewSets;
    flecs::query<const scene::WorldTransformComponent, const scene::StaticMeshComponent>       m_meshQuery;
    flecs::query<const scene::WorldTransformComponent, const scene::DirectionalLightComponent> m_lightQuery;
};
}  // namespace spark::render
