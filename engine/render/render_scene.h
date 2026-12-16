#pragma once
#include "mesh_gpu.h"
#include "scene/scene.h"
#include "rhi/descriptor_set.h"
#include "rhi/image.h"

namespace spark::render {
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
    scene::Scene&                                                                  m_scene;
    std::vector<MeshGpuHandle>                                                     m_meshes;
    std::vector<rhi::ImageHandle>                                                  m_textures;
    std::vector<MaterialGpu>                                                       m_materials;
    flecs::query<const scene::WorldTransformComponent, const scene::MeshComponent> m_meshQuery;
};
}  // namespace spark::render
