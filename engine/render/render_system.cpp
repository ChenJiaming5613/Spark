#include "render_system.h"
#include "render_scene.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include "base/log.h"
#include "rhi/command_buffer.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/render_pass.h"
#include "render/ui/imgui_layer.h"
#include "render/ui/imgui_platform.h"
#include "scene/scene.h"
#include "scene/scene_components.h"
#include "utils/file.h"

namespace spark::render {
namespace {

static_assert(sizeof(math::mat4) == 64);
constexpr VkDescriptorSetLayoutBinding kViewBindings[]{
    {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
};
constexpr VkPushConstantRange               kModelRange{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(math::mat4)};
constexpr VkVertexInputBindingDescription   kVertexBinding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
constexpr VkVertexInputAttributeDescription kVertexAttributes[]{
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
    {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, tangent)},
    {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, texCoord)},
    {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, color)},
};

bool ReadShader(const char* path, std::vector<uint32_t>& spirv)
{
    if(!utils::ReadFile(path, spirv) || spirv.size() <= 5 || spirv.front() != 0x07230203U)
    {
        SPARK_LOG_ERROR("Missing or invalid SPIR-V: '{}'.", path);
        return false;
    }
    for(size_t offset = 5; offset < spirv.size();)
    {
        const auto words = spirv[offset] >> 16;
        if(words == 0 || words > spirv.size() - offset)
        {
            SPARK_LOG_ERROR("Invalid SPIR-V instruction length in '{}'.", path);
            return false;
        }
        offset += words;
    }
    return true;
}

}  // namespace

RenderSystem::RenderSystem() = default;
RenderSystem::~RenderSystem()
{
    // The caller guarantees GPU work has completed before destruction.
    if(m_imguiLayer)
    {
        m_imguiLayer->Shutdown();
        m_imguiLayer.reset();
    }
}

bool RenderSystem::Init(rhi::Device& device)
{
    RenderSystemCreateInfo info{};
    info.device = &device;
    return Init(info);
}

bool RenderSystem::Init(const RenderSystemCreateInfo& info)
{
    if(!info.device || info.device->GetFrameContextCount() == 0)
    {
        SPARK_LOG_ERROR("RenderSystem initialization requires a valid Device with frame contexts.");
        return false;
    }
    const bool wantsImGui = info.imguiPlatform != nullptr;
    if(wantsImGui
       && (!info.context || !info.imguiRenderPass || info.imguiRenderPass->colorAttachmentCount == 0
           || !info.imguiRenderPass->colorAttachments[0]))
    {
        SPARK_LOG_ERROR("ImGui requires a Context and an initial render pass with a color attachment.");
        return false;
    }
    const Hash passHash = wantsImGui ? rhi::RenderPass::CalculateHash(*info.imguiRenderPass) : 0;
    if(m_device)
    {
        if(m_device != info.device || m_imguiEnabled != wantsImGui
           || (wantsImGui && (m_imguiPlatform != info.imguiPlatform || m_imguiPassHash != passHash)))
        {
            SPARK_LOG_ERROR("RenderSystem cannot change Device, ImGui platform or UI state after initialization.");
            return false;
        }
        return true;
    }

    m_device = info.device;
    if(!wantsImGui)
        return true;

    auto layer = std::make_unique<ImGuiLayer>();
    if(!layer->Init(*info.context, *info.device, *info.imguiPlatform, *info.imguiRenderPass))
        return false;

    m_imguiLayer    = std::move(layer);
    m_imguiPlatform = info.imguiPlatform;
    m_imguiPassHash = passHash;
    m_imguiFrameId  = std::numeric_limits<uint64_t>::max();
    m_imguiEnabled  = true;
    return true;
}

bool RenderSystem::ImGuiUsesTouch() const
{
    return m_imguiLayer && m_imguiLayer->UsesTouch();
}

bool RenderSystem::BeginFrame()
{
    if(!m_device)
    {
        SPARK_LOG_ERROR("RenderSystem must be initialized before BeginFrame.");
        return false;
    }
    if(!m_imguiEnabled)
        return true;

    const auto frameId = m_device->GetFrameId();
    if(m_imguiFrameOpen || m_imguiFrameId == frameId)
    {
        SPARK_LOG_ERROR("RenderSystem requires exactly one completed BeginFrame per frame.");
        return false;
    }
    m_imguiFrameId   = frameId;
    m_imguiFrameOpen = true;
    m_imguiLayer->NewFrame();
    return true;
}

void RenderSystem::AbandonImGuiFrame()
{
    if(m_imguiEnabled && m_imguiFrameOpen)
    {
        m_imguiLayer->CancelFrame();
        m_imguiFrameOpen = false;
    }
}

bool RenderSystem::InitForwardResources()
{
    if(m_pipelineLayout)
        return true;
    auto&                 device = *m_device;
    std::vector<uint32_t> vertex, fragment, encode;
    if(!ReadShader("shaders/forward_VSMain.vert.spv", vertex) || !ReadShader("shaders/forward_PSMain.frag.spv", fragment)
       || !ReadShader("shaders/forward_PSMain.srgb.frag.spv", encode))
        return false;
    std::array<VkDescriptorSetLayoutBinding, 5> textureBindings{};
    for(uint32_t i = 0; i < textureBindings.size(); ++i)
        textureBindings[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    const std::array layouts{device.RequestDescriptorSetLayout(kViewBindings), device.RequestDescriptorSetLayout(textureBindings)};
    if(!layouts[0] || !layouts[1])
        return false;
    const auto* pipelineLayout = device.RequestPipelineLayout(layouts, std::span{&kModelRange, 1});
    auto        sampler        = device.CreateSampler(
        {VK_FILTER_LINEAR, VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_REPEAT});
    if(!pipelineLayout || !sampler)
        return false;
    std::vector<FrameResources> frames(device.GetFrameContextCount());
    for(auto& frame : frames)
    {
        frame.view =
            device.CreateBuffer({sizeof(ViewUniform), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, rhi::BufferMemoryType::HostVisible});
        frame.lights = device.CreateBuffer({MaxDirectionalLights * sizeof(DirectionalLightGpu),
                                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, rhi::BufferMemoryType::HostVisible});
        if(!frame.view || !frame.lights)
            return false;
    }
    m_frames         = std::move(frames);
    m_sampler        = std::move(sampler);
    m_vertexSpirv    = std::move(vertex);
    m_fragmentSpirv  = std::move(fragment);
    m_encodePS       = std::move(encode);
    m_pipelineLayout = pipelineLayout;
    return true;
}

bool RenderSystem::RenderSceneWork(rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& pass, const RenderView& view)
{
    if(!m_renderScene || m_renderScene->m_meshes.empty())
        return true;
    if(!std::isfinite(view.exposure) || view.exposure < 0.F || !pass.colorAttachments[0]
       || !std::isfinite(math::dot(view.cameraPosition, view.cameraPosition)))
        return false;

    const auto                                            slot  = m_device->GetFrameId() % m_frames.size();
    const auto&                                           frame = m_frames[slot];
    std::array<DirectionalLightGpu, MaxDirectionalLights> lights{};
    uint32_t                                              count   = 0;
    const auto                                            invalid = m_renderScene->m_lightQuery.find(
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

    const auto                      format = pass.colorAttachments[0]->GetImage().GetFormat();
    const bool                      encode = (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_B8G8R8A8_UNORM)
                                             && pass.colorAttachments[0] == &m_device->GetBackbufferImageView();
    const rhi::GraphicsPipelineDesc pipelineDesc{
        .vertexSpirv      = m_vertexSpirv,
        .fragmentSpirv    = encode ? m_encodePS : m_fragmentSpirv,
        .vertexEntry      = "VSMain",
        .fragmentEntry    = "PSMain",
        .topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
        .cullMode         = VK_CULL_MODE_NONE,
        .depthTestEnable  = true,
        .depthWriteEnable = true,
        .vertexBindings   = std::span{&kVertexBinding, 1},
        .vertexAttributes = kVertexAttributes,
        .pipelineLayout   = m_pipelineLayout,
    };
    auto pipeline = m_device->RequestGraphicsPipeline(pass, pipelineDesc);
    if(!pipeline || !cmd.BindGraphicsPipeline(*pipeline) || !cmd.SetViewportAndScissor(pass.renderArea))
        return false;

    const auto failed = m_renderScene->m_meshQuery.find([&](flecs::entity entity, const scene::WorldTransformComponent& world,
                                                            const scene::StaticMeshComponent& component) {
        auto id = component.mesh;
        if(id.index >= m_renderScene->m_meshes.size())
        {
            SPARK_LOG_ERROR("Entity {} references an unloaded mesh {}", entity.id(), id.index);
            return true;
        }
        const auto& mesh     = m_renderScene->m_meshes[id.index];
        const auto  material = component.material;
        if(mesh.geometryIndex >= m_renderScene->m_geometries.size() || !m_renderScene->m_geometries[mesh.geometryIndex]
           || (material.IsValid() && material.index >= m_renderScene->m_materials.size() - 1))
        {
            SPARK_LOG_ERROR("Entity {} references invalid geometry or material", entity.id());
            return true;
        }
        const auto& geometry = *m_renderScene->m_geometries[mesh.geometryIndex];
        if(!cmd.BindVertexBuffer(0, geometry.GetVertexBuffer(), 0)
           || !cmd.BindIndexBuffer(geometry.GetIndexBuffer(), 0, geometry.GetIndexType())
           || !cmd.PushConstants(VK_SHADER_STAGE_VERTEX_BIT, 0, std::as_bytes(std::span{&world.matrix, 1})))
            return true;
        const auto& binding =
            material.IsValid() ? m_renderScene->m_materials[material.index] : m_renderScene->m_materials.back();
        if(!cmd.BindDescriptorSet(0, *m_renderScene->m_viewSets[slot], std::span{&binding.dynamicOffset, 1})
           || !cmd.BindDescriptorSet(1, *binding.textureSet))
            return true;
        return !cmd.DrawIndexed(mesh.indexCount, 1, mesh.firstIndex, mesh.vertexOffset, 0);
    });
    return !failed;
}

bool RenderSystem::Render(rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& pass, const RenderView& view)
{
    if(!m_device || cmd.GetDevice() != m_device || m_failedStaging)
    {
        SPARK_LOG_ERROR("RenderSystem is unavailable for the command buffer's Device.");
        AbandonImGuiFrame();
        return false;
    }
    const auto frameId = m_device->GetFrameId();
    if(m_hasRendered && m_lastFrameId == frameId)
    {
        SPARK_LOG_ERROR("RenderSystem accepts only one Render call per frame.");
        AbandonImGuiFrame();
        return false;
    }
    m_hasRendered = true;
    m_lastFrameId = frameId;

    if(cmd.GetFrameId() != frameId || !cmd.IsRenderPassOpen() || pass.renderArea.extent.width == 0
       || pass.renderArea.extent.height == 0)
    {
        SPARK_LOG_ERROR("RenderSystem requires the current frame's open pass and a valid render area and frame slot.");
        AbandonImGuiFrame();
        return false;
    }

    if(m_imguiEnabled)
    {
        if(!m_imguiFrameOpen || m_imguiFrameId != frameId)
        {
            SPARK_LOG_ERROR("RenderSystem requires BeginFrame for the current frame before Render.");
            return false;
        }
        if(pass.colorAttachmentCount == 0 || !pass.colorAttachments[0] || rhi::RenderPass::CalculateHash(pass) != m_imguiPassHash)
        {
            SPARK_LOG_ERROR("Render pass is incompatible with the ImGui pipeline.");
            AbandonImGuiFrame();
            return false;
        }
    }

    if(!RenderSceneWork(cmd, pass, view))
    {
        AbandonImGuiFrame();
        return false;
    }

    if(m_imguiEnabled)
    {
        m_imguiLayer->EndFrame();
        m_imguiLayer->Execute(cmd);
        m_imguiFrameOpen = false;
    }
    return true;
}
}  // namespace spark::render
