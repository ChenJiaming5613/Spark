#include "ui/imgui_renderer.h"

#include <algorithm>

#include "base/log.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "rhi/render_pass.h"

#include <imgui.h>
#include <imgui_impl_vulkan.h>

namespace spark::ui {
namespace {

void CheckVkResult(VkResult result)
{
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("ImGui Vulkan backend reported VkResult {}.", static_cast<int>(result));
    }
}

}  // namespace

ImGuiRenderer::~ImGuiRenderer()
{
    Shutdown();
}

bool ImGuiRenderer::Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& backbufferPass)
{
    if(m_initialized)
    {
        return false;
    }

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
    initInfo.PipelineInfoMain.RenderPass = device.GetRenderPass(backbufferPass);
    initInfo.PipelineInfoMain.Subpass    = 0;
    initInfo.UseDynamicRendering         = false;
    initInfo.MinAllocationSize           = 1024U * 1024U;
    initInfo.CheckVkResultFn             = CheckVkResult;

    if(initInfo.PipelineInfoMain.RenderPass == VK_NULL_HANDLE || !ImGui_ImplVulkan_Init(&initInfo))
    {
        SPARK_LOG_ERROR("Failed to initialize ImGui Vulkan backend.");
        return false;
    }
    m_initialized = true;
    return true;
}

void ImGuiRenderer::NewFrame()
{
    if(m_initialized)
    {
        ImGui_ImplVulkan_NewFrame();
    }
}

void ImGuiRenderer::Render(VkCommandBuffer cmd)
{
    if(!m_initialized || cmd == VK_NULL_HANDLE)
    {
        return;
    }
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}

void ImGuiRenderer::Shutdown()
{
    if(m_initialized)
    {
        ImGui_ImplVulkan_Shutdown();
        m_initialized = false;
    }
}

}  // namespace spark::ui
