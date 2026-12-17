#include "ui/imgui_layer.h"

#include <algorithm>

#include "base/log.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "rhi/render_pass.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

namespace spark::ui {
namespace {

void CheckVkResult(VkResult result)
{
    if(result != VK_SUCCESS)
        SPARK_LOG_ERROR("ImGui Vulkan backend reported VkResult {}.", static_cast<int>(result));
}

}  // namespace

ImGuiLayer::~ImGuiLayer()
{
    Shutdown();
}

bool ImGuiLayer::Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& backbufferPass, SDL_Window* window)
{
    if(m_initialized || window == nullptr)
        return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    const float displayScale = SDL_GetWindowDisplayScale(window);
    if(displayScale > 0.F)
    {
        ImGui::GetStyle().ScaleAllSizes(displayScale);
        ImGui::GetStyle().FontScaleDpi = displayScale;
    }
#if defined(__ANDROID__)
    ImGui::GetStyle().TouchExtraPadding = ImVec2(4.F, 4.F);
#endif

    if(!ImGui_ImplSDL3_InitForVulkan(window))
    {
        ImGui::DestroyContext();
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
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    m_initialized = true;
    return true;
}

void ImGuiLayer::ProcessEvent(const SDL_Event& event)
{
    if(m_initialized)
        ImGui_ImplSDL3_ProcessEvent(&event);
}

void ImGuiLayer::NewFrame()
{
    if(!m_initialized)
        return;
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::Render(VkCommandBuffer cmd)
{
    if(!m_initialized || cmd == VK_NULL_HANDLE)
        return;
    ImGui::Render();
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}

bool ImGuiLayer::WantsKeyboard() const
{
    return m_initialized && ImGui::GetIO().WantCaptureKeyboard;
}

bool ImGuiLayer::WantsMouse() const
{
    return m_initialized && ImGui::GetIO().WantCaptureMouse;
}

void ImGuiLayer::Shutdown()
{
    if(!m_initialized)
        return;
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    m_initialized = false;
}

}  // namespace spark::ui
