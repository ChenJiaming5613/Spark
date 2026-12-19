#include "forward_lit_pass.h"
#include "render/render_system.h"
#include "render/render_scene.h"
#include "base/log.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include <cmath>
namespace spark::render {
namespace {
constexpr VkVertexInputBindingDescription   kVertexBinding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
constexpr VkVertexInputAttributeDescription kVertexAttributes[]{
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
    {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, tangent)},
    {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, texCoord)},
    {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)},
};

}  // namespace
void ForwardLitPass::Setup(RenderGraphPass& pass)
{
    pass.AddColorOutput("SceneColor", {});
    pass.SetDepthStencilOutput("SceneDepth", {.format = m_system.m_depthFormat});
    pass.SetClearColor(0, {.float32 = {0.04f, 0.04f, 0.04f, 1.f}});
    pass.SetClearDepthStencil({1.f, 0});
}

bool ForwardLitPass::Execute(RenderGraphContext& context)
{
    auto&       cmd  = context.GetCommandBuffer();
    const auto& pass = context.GetRenderPassInfo();
    const auto& view = m_system.m_view;

    const auto& sceneData = m_system.m_renderScene;
    if(!sceneData || sceneData->m_meshes.empty())
        return true;
    if(!std::isfinite(view.exposure) || view.exposure < 0.F || !pass.colorAttachments[0]
       || !std::isfinite(math::dot(view.cameraPosition, view.cameraPosition)))
        return false;

    const auto                                            slot  = m_system.m_device->GetFrameContextIndex();
    const auto&                                           frame = m_system.m_frames[slot];
    std::array<DirectionalLightGpu, MaxDirectionalLights> lights{};
    uint32_t                                              count   = 0;
    const auto                                            invalid = sceneData->m_lightQuery.find(
        [&](const scene::WorldTransformComponent& world, const scene::DirectionalLightComponent& light) {
            const auto  direction = -math::vec3(world.matrix[2]);
            const float length    = math::length(direction);
            const auto  radiance  = light.color * light.intensity;
            if(count == lights.size() || !(length > 0.F) || !std::isfinite(length) || !std::isfinite(light.intensity)
               || light.intensity < 0.F || math::any(math::lessThan(light.color, math::vec3(0.F)))
               || !std::isfinite(radiance.x) || !std::isfinite(radiance.y) || !std::isfinite(radiance.z))
                return true;
            lights[count++] = {math::vec4(direction / length, 0.F), math::vec4(radiance, 0.F)};
            return false;
        });
    if(invalid)
    {
        SPARK_LOG_ERROR("Invalid directional light or light count exceeds {}.", MaxDirectionalLights);
        return false;
    }
    const ViewUniform uniform{view.viewProjection, math::vec4(view.cameraPosition, 0.F), count, view.exposure};
    if(!frame.view->WriteHostData(0, std::as_bytes(std::span{&uniform, 1}))
       || (count && !frame.lights->WriteHostData(0, std::as_bytes(std::span{lights.data(), count}))))
        return false;

    const auto format = pass.colorAttachments[0]->GetImage().GetFormat();
    const bool encode = (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_B8G8R8A8_UNORM)
                        && pass.colorAttachments[0] == &m_system.m_device->GetBackbufferImageView();
    const rhi::GraphicsPipelineDesc pipelineDesc{
        .vertexSpirv      = m_system.m_vertexSpirv,
        .fragmentSpirv    = encode ? m_system.m_encodePS : m_system.m_fragmentSpirv,
        .vertexEntry      = "VSMain",
        .fragmentEntry    = "PSMain",
        .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .cullMode         = VK_CULL_MODE_NONE,
        .depthTestEnable  = true,
        .depthWriteEnable = true,
        .vertexBindings   = std::span{&kVertexBinding, 1},
        .vertexAttributes = kVertexAttributes,
        .pipelineLayout   = m_system.m_pipelineLayout,
    };
    auto pipeline = m_system.m_device->RequestGraphicsPipeline(pass, pipelineDesc);
    if(!pipeline || !cmd.BindGraphicsPipeline(*pipeline) || !cmd.SetViewportAndScissor(pass.renderArea))
        return false;

    const auto failed = sceneData->m_meshQuery.find([&](flecs::entity entity, const scene::WorldTransformComponent& world,
                                                        const scene::StaticMeshComponent& component) {
        auto id = component.mesh;
        if(id.index >= sceneData->m_meshes.size())
        {
            SPARK_LOG_ERROR("Entity {} references an unloaded mesh {}", entity.id(), id.index);
            return true;
        }
        const auto& mesh     = sceneData->m_meshes[id.index];
        const auto  material = component.material;
        if(mesh.geometryIndex >= sceneData->m_geometries.size() || !sceneData->m_geometries[mesh.geometryIndex]
           || (material.IsValid() && material.index >= sceneData->m_materials.size() - 1))
        {
            SPARK_LOG_ERROR("Entity {} references invalid geometry or material", entity.id());
            return true;
        }
        const auto& geometry = *sceneData->m_geometries[mesh.geometryIndex];
        if(!cmd.BindVertexBuffer(0, geometry.GetVertexBuffer(), 0)
           || !cmd.BindIndexBuffer(geometry.GetIndexBuffer(), 0, geometry.GetIndexType())
           || !cmd.PushConstants(VK_SHADER_STAGE_VERTEX_BIT, 0, std::as_bytes(std::span{&world.matrix, 1})))
            return true;
        const auto& binding = material.IsValid() ? sceneData->m_materials[material.index] : sceneData->m_materials.back();
        if(!cmd.BindDescriptorSet(0, *sceneData->m_viewSets[slot], std::span{&binding.dynamicOffset, 1})
           || !cmd.BindDescriptorSet(1, *binding.textureSet))
            return true;
        return !cmd.DrawIndexed(mesh.indexCount, 1, mesh.firstIndex, mesh.vertexOffset, 0);
    });
    return !failed;
}

}  // namespace spark::render
