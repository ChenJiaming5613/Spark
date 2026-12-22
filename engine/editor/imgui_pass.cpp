#include "editor/imgui_pass.h"

#include <algorithm>

#include <imgui.h>
#include <imgui_impl_vulkan.h>

#include "base/log.h"
#include "render/render_graph/render_graph_pass.h"
#include "rhi/command_buffer.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "rhi/render_pass.h"
#include "utils/file.h"

namespace spark::editor {
namespace {

bool IsSrgbFormat(VkFormat format)
{
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB || format == VK_FORMAT_A8B8G8R8_SRGB_PACK32;
}

bool ReadShader(const char* path, std::vector<uint32_t>& spirv)
{
    if(!utils::ReadFile(path, spirv))
    {
        SPARK_LOG_ERROR("Missing or invalid SPIR-V: '{}'.", path);
        spirv.clear();
        return false;
    }
    return true;
}

void CheckVkResult(VkResult result)
{
    if(result != VK_SUCCESS)
        SPARK_LOG_ERROR("ImGui Vulkan backend reported VkResult {}.", static_cast<int>(result));
}

}  // namespace

ImGuiPass::~ImGuiPass()
{
    Shutdown();
}

bool ImGuiPass::Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& pass)
{
    if(m_initialized)
        return false;

    const auto& queueInfo  = context.GetQueueInfo();
    const auto  queueIndex = static_cast<size_t>(rhi::QueueType::Graphics);

    ImGui_ImplVulkan_InitInfo initInfo{};
    initInfo.ApiVersion                  = VK_API_VERSION_1_1;
    initInfo.Instance                    = context.GetInstance();
    initInfo.PhysicalDevice              = context.GetPhysicalDevice();
    initInfo.Device                      = device.GetDevice();
    initInfo.QueueFamily                 = queueInfo.queueFamilyIndices[queueIndex];
    initInfo.Queue                       = queueInfo.queues[queueIndex];
    initInfo.DescriptorPoolSize          = 8;  // backend-owned pool; font atlas + a few user textures
    initInfo.MinImageCount               = 2;
    initInfo.ImageCount                  = std::max(2U, device.GetFrameContextCount());
    initInfo.PipelineInfoMain.RenderPass = device.GetRenderPass(pass);
    initInfo.PipelineInfoMain.Subpass    = 0;
    initInfo.UseDynamicRendering         = false;
    initInfo.MinAllocationSize           = 1024U * 1024U;
    initInfo.CheckVkResultFn             = CheckVkResult;

    m_srgbVertSpirv.clear();
    m_srgbFragSpirv.clear();
    if(pass.colorAttachmentCount > 0 && pass.colorAttachments[0] != nullptr
       && IsSrgbFormat(pass.colorAttachments[0]->GetImage().GetFormat()))
    {
        if(!ReadShader("shaders/imgui_srgb.vert.spv", m_srgbVertSpirv) || !ReadShader("shaders/imgui_srgb.frag.spv", m_srgbFragSpirv))
        {
            m_srgbVertSpirv.clear();
            m_srgbFragSpirv.clear();
            return false;
        }
        initInfo.CustomShaderVertCreateInfo.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        initInfo.CustomShaderVertCreateInfo.codeSize = m_srgbVertSpirv.size() * sizeof(uint32_t);
        initInfo.CustomShaderVertCreateInfo.pCode    = m_srgbVertSpirv.data();
        initInfo.CustomShaderFragCreateInfo.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        initInfo.CustomShaderFragCreateInfo.codeSize = m_srgbFragSpirv.size() * sizeof(uint32_t);
        initInfo.CustomShaderFragCreateInfo.pCode    = m_srgbFragSpirv.data();
    }

    if(initInfo.PipelineInfoMain.RenderPass == VK_NULL_HANDLE || !ImGui_ImplVulkan_Init(&initInfo))
    {
        m_srgbVertSpirv.clear();
        m_srgbFragSpirv.clear();
        SPARK_LOG_ERROR("Failed to initialize ImGui Vulkan backend.");
        return false;
    }
    m_renderPassHash = rhi::RenderPass::CalculateHash(pass);
    m_initialized    = true;
    return true;
}

void ImGuiPass::NewFrame()
{
    if(m_initialized)
        ImGui_ImplVulkan_NewFrame();
}

void ImGuiPass::Setup(render::RenderGraphPass& pass)
{
    pass.AddColorOutput("FinalColor", {}, "SceneColor");
}

bool ImGuiPass::Execute(render::RenderGraphContext& context)
{
    if(!m_initialized || rhi::RenderPass::CalculateHash(context.GetRenderPassInfo()) != m_renderPassHash)
    {
        SPARK_LOG_ERROR("Render pass is incompatible with the ImGui pipeline.");
        return false;
    }
    auto* data = ImGui::GetDrawData();
    if(data && data->CmdListsCount > 0)
        ImGui_ImplVulkan_RenderDrawData(data, context.GetCommandBuffer().GetCommandBuffer());
    return true;
}

void ImGuiPass::Shutdown()
{
    if(m_initialized)
    {
        ImGui_ImplVulkan_Shutdown();
        m_initialized = false;
    }
    m_srgbVertSpirv.clear();
    m_srgbFragSpirv.clear();
}

}  // namespace spark::editor
