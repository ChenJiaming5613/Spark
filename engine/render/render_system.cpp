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
    // Release borrowed pass references before tearing down the UI backend.
    m_renderGraph.Reset();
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
        m_renderGraph.Reset();
        m_depthFormat = VK_FORMAT_UNDEFINED;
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
    const auto* defaultSampler = device.RequestSampler({
        .minFilter    = VK_FILTER_LINEAR,
        .magFilter    = VK_FILTER_LINEAR,
        .mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .maxLod       = 0.0F,
    });
    if(!pipelineLayout || !defaultSampler)
        return false;
    struct alignas(16) DummyVertexAttributes
    {
        alignas(16) math::vec3 normal{0.F, 1.F, 0.F};
        alignas(16) math::vec4 tangent{1.F, 0.F, 0.F, 1.F};
        alignas(16) math::vec2 texCoord{0.F, 0.F};
        alignas(16) math::vec4 color{1.F, 1.F, 1.F, 1.F};
    };
    static_assert(sizeof(DummyVertexAttributes) == 64 && offsetof(DummyVertexAttributes, normal) == 0
                  && offsetof(DummyVertexAttributes, tangent) == 16 && offsetof(DummyVertexAttributes, texCoord) == 32
                  && offsetof(DummyVertexAttributes, color) == 48);
    const DummyVertexAttributes dummyDefaults{};
    auto                        dummyVertexBuffer =
        device.CreateBuffer({sizeof(dummyDefaults), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, rhi::BufferMemoryType::HostVisible});
    if(!dummyVertexBuffer || !dummyVertexBuffer->WriteHostData(0, std::as_bytes(std::span{&dummyDefaults, 1})))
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
    m_frames            = std::move(frames);
    m_dummyVertexBuffer = std::move(dummyVertexBuffer);
    m_defaultSampler    = defaultSampler;
    m_vertexSpirv       = std::move(vertex);
    m_fragmentSpirv     = std::move(fragment);
    m_encodePS          = std::move(encode);
    m_pipelineLayout    = pipelineLayout;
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
    m_depthFormat = depth;
    m_renderGraph.AddPass("ForwardLit", m_forwardLitPass);
    if(m_imguiEnabled)
        m_renderGraph.AddPass("ImGui", m_imguiLayer->GetPass());
    m_renderGraph.SetBackbufferSource(m_imguiEnabled ? "FinalColor" : "SceneColor");
    if(!m_renderGraph.Compile(output))
    {
        m_renderGraph.Reset();
        m_depthFormat = VK_FORMAT_UNDEFINED;
        return false;
    }
    m_output = output;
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
    if(!PrepareGraph(m_device->GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth)))
    {
        AbandonImGuiFrame();
        return false;
    }
    if(m_imguiEnabled)
    {
        m_imguiLayer->EndFrame();
        m_imguiFrameOpen = false;
    }
    return m_renderGraph.Execute(*m_device);
}
}  // namespace spark::render
