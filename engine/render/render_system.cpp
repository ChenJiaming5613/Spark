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
constexpr VkPushConstantRange kModelRange{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(math::mat4)};
bool                          ReadShader(const char* path, std::vector<uint32_t>& spirv)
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
    const auto initialPass = wantsImGui ? info.device->GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth) :
                                          rhi::RenderPassInfo{};
    if(wantsImGui
       && (!info.context || !initialPass.depthStencilAttachment || initialPass.colorAttachmentCount == 0
           || !initialPass.colorAttachments[0]))
    {
        SPARK_LOG_ERROR("ImGui requires a Context and an initial render pass with a color attachment.");
        return false;
    }
    const Hash passHash = wantsImGui ? rhi::RenderPass::CalculateHash(initialPass) : 0;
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

    if(!wantsImGui)
    {
        m_device = info.device;
        return true;
    }

    auto layer = std::make_unique<ImGuiLayer>();
    if(!layer->Init(*info.context, *info.device, *info.imguiPlatform, initialPass))
        return false;

    m_device        = info.device;
    m_context       = info.context;
    m_imguiLayer    = std::move(layer);
    m_imguiPlatform = info.imguiPlatform;
    m_imguiPassHash = passHash;
    m_imguiFrameId  = std::numeric_limits<uint64_t>::max();
    m_imguiEnabled  = true;
    return true;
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
    const auto info = m_device->GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
    if(!info.depthStencilAttachment)
        return false;
    const auto hash = rhi::RenderPass::CalculateHash(info);
    if(hash != m_imguiPassHash)
    {
        m_device->WaitIdle();
        m_imguiLayer->Shutdown();
        if(!m_imguiLayer->Init(*m_context, *m_device, *m_imguiPlatform, info))
            return false;
        m_imguiPassHash = hash;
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


bool RenderSystem::PrepareGraph(const rhi::RenderPassInfo& pass)
{
    if(!pass.colorAttachments[0] || !pass.depthStencilAttachment)
        return false;
    const auto           depth = pass.depthStencilAttachment->GetImage().GetFormat();
    const BackbufferInfo output{pass.renderArea.extent, pass.colorAttachments[0]->GetImage().GetFormat()};
    if(m_depthFormat == depth && m_output.format == output.format && m_output.extent.width == output.extent.width
       && m_output.extent.height == output.extent.height)
        return true;

    if(m_depthFormat != VK_FORMAT_UNDEFINED)
    {
        m_device->WaitIdle();
        m_renderGraph.Reset();
    }
    auto& forward = m_renderGraph.AddPass("ForwardLit");
    forward.AddColorOutput("SceneColor", {});
    forward.SetDepthStencilOutput("SceneDepth", {.format = depth});
    forward.SetClearColor(0, {.float32 = {0.04f, 0.04f, 0.04f, 1.f}});
    forward.SetClearDepthStencil({1.f, 0});
    forward.SetExecute([this](RenderGraphContext& ctx) { return m_forwardLitPass.Execute(ctx); });
    if(m_imguiEnabled)
    {
        auto& ui = m_renderGraph.AddPass("ImGui");
        ui.AddColorOutput("FinalColor", {}, "SceneColor");
        ui.SetExecute([this](RenderGraphContext& ctx) {
            if(rhi::RenderPass::CalculateHash(ctx.GetRenderPassInfo()) != m_imguiPassHash)
            {
                SPARK_LOG_ERROR("Render pass is incompatible with the ImGui pipeline.");
                return false;
            }
            m_imguiLayer->EndFrame();
            m_imguiFrameOpen = false;
            m_imguiLayer->Execute(ctx.GetCommandBuffer());
            return true;
        });
    }
    m_renderGraph.SetBackbufferSource(m_imguiEnabled ? "FinalColor" : "SceneColor");
    if(!m_renderGraph.Compile(output))
        return false;
    m_output      = output;
    m_depthFormat = depth;
    return true;
}

bool RenderSystem::Render(const RenderView& view)
{
    if(!m_device || m_failedStaging)
    {
        AbandonImGuiFrame();
        return false;
    }
    const auto frame = m_device->GetFrameId();
    if((m_hasRendered && m_lastFrameId == frame) || (m_imguiEnabled && (!m_imguiFrameOpen || m_imguiFrameId != frame)))
    {
        SPARK_LOG_ERROR("Render requires a fresh frame and an open UI frame when enabled.");
        AbandonImGuiFrame();
        return false;
    }
    m_hasRendered = true;
    m_lastFrameId = frame;
    m_view        = view;
    if(!PrepareGraph(m_device->GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth))
       || !m_renderGraph.Execute(*m_device))
    {
        AbandonImGuiFrame();
        return false;
    }
    return true;
}
}  // namespace spark::render
