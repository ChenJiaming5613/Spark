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

struct MaterialGpu
{
    glm::vec4                baseColorFactor{1.f};
    rhi::DescriptorSetHandle set;
};

// Borrow the world only while its GPU resources are loaded.
class RenderScene
{
    friend class RenderSystem;

public:
    explicit RenderScene(scene::Scene& source);

private:
    scene::Scene&                                                                        m_scene;
    std::vector<GeometryGpuHandle>                                                       m_geometries;
    std::vector<MeshGpu>                                                                 m_meshes;
    std::vector<rhi::ImageHandle>                                                        m_textures;
    std::vector<MaterialGpu>                                                             m_materials;
    flecs::query<const scene::WorldTransformComponent, const scene::StaticMeshComponent> m_meshQuery;
};
}  // namespace spark::render
