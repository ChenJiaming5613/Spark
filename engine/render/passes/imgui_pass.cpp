#include "render/passes/imgui_pass.h"

#include <algorithm>

#include <imgui.h>
#include <imgui_impl_vulkan.h>

#include "base/log.h"
#include "render/render_graph/render_graph_pass.h"
#include "rhi/command_buffer.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "rhi/render_pass.h"

namespace spark::render {
namespace {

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

    if(initInfo.PipelineInfoMain.RenderPass == VK_NULL_HANDLE || !ImGui_ImplVulkan_Init(&initInfo))
    {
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

void ImGuiPass::Setup(RenderGraphPass& pass)
{
    pass.AddColorOutput("FinalColor", {}, "SceneColor");
}

bool ImGuiPass::Execute(RenderGraphContext& context)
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
}

}  // namespace spark::render
