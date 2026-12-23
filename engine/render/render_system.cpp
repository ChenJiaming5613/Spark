#include "render_system.h"
#include "render_scene.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include "base/log.h"
#include "profiler/profiler.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/render_pass.h"
#include "scene/scene.h"
#include "scene/scene_components.h"
#include "utils/file.h"

namespace spark::render {
namespace {

static_assert(sizeof(math::mat4) == 64);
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
    m_renderGraph.Reset();
}

bool RenderSystem::Init(rhi::Device& device)
{
    if(device.GetFrameContextCount() == 0)
    {
        SPARK_LOG_ERROR("RenderSystem initialization requires a valid Device with frame contexts.");
        return false;
    }
    if(m_device)
    {
        if(m_device != &device)
        {
            SPARK_LOG_ERROR("RenderSystem cannot change Device after initialization.");
            return false;
        }
        return true;
    }
    m_device = &device;
    return true;
}

void RenderSystem::SetPostSceneGraphBuilder(PostSceneGraphBuilder builder)
{
    ResetGraph();
    m_postSceneBuilder = std::move(builder);
}

void RenderSystem::ResetGraph()
{
    m_renderGraph.Reset();
    m_depthFormat = VK_FORMAT_UNDEFINED;
    m_output      = {};
}

void RenderSystem::SetSceneExtent(std::optional<VkExtent2D> extent)
{
    if(extent && (extent->width == 0U || extent->height == 0U))
        extent.reset();
    m_sceneExtent = extent;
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
    const std::array stages{
        rhi::ShaderStageInfo{vertex, "VSMain"},
        rhi::ShaderStageInfo{fragment, "PSMain"},
    };
    constexpr std::array overrides{
        rhi::DescriptorBindingOverride{0, 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC},
    };
    const auto* pipelineLayout = device.RequestPipelineLayoutFromShaders(stages, overrides);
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
    SPARK_PROFILE_SCOPE("RenderSystem::PrepareGraph");
    if(!pass.colorAttachments[0] || !pass.depthStencilAttachment)
        return false;
    const auto           depth        = pass.depthStencilAttachment->GetImage().GetFormat();
    const VkExtent2D     renderExtent = m_sceneExtent.value_or(pass.renderArea.extent);
    const BackbufferInfo output{pass.renderArea.extent, pass.colorAttachments[0]->GetImage().GetFormat(), renderExtent};
    if(m_depthFormat == depth && m_output.format == output.format && m_output.extent.width == output.extent.width
       && m_output.extent.height == output.extent.height && m_output.renderExtent.width == output.renderExtent.width
       && m_output.renderExtent.height == output.renderExtent.height)
        return true;

    if(m_depthFormat != VK_FORMAT_UNDEFINED)
    {
        m_device->WaitIdle();
        m_renderGraph.Reset();
    }
    m_depthFormat = depth;
    m_renderGraph.AddPass("ForwardLit", m_forwardLitPass);
    std::string_view backbufferSource = "SceneColor";
    if(m_postSceneBuilder)
    {
        const std::string_view customOutput = m_postSceneBuilder(m_renderGraph, "SceneColor");
        if(!customOutput.empty())
            backbufferSource = customOutput;
    }
    m_renderGraph.SetBackbufferSource(backbufferSource);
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
    SPARK_PROFILE_SCOPE("RenderSystem::Render");
    if(!m_device || m_failedStaging)
        return false;
    const auto frame = m_device->GetFrameId();
    if(m_hasRendered && m_lastFrameId == frame)
    {
        SPARK_LOG_ERROR("Render requires a fresh frame.");
        return false;
    }
    m_hasRendered = true;
    m_lastFrameId = frame;
    m_view        = view;
    if(!PrepareGraph(m_device->GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth)))
        return false;
    return m_renderGraph.Execute(*m_device);
}
}  // namespace spark::render
