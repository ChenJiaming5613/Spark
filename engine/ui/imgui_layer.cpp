#include "ui/imgui_layer.h"

#include <utility>

#include "base/log.h"

#include <imgui.h>

namespace spark::ui {

bool UiRect::Contains(glm::vec2 point) const
{
    return point.x >= minX && point.x <= maxX && point.y >= minY && point.y <= maxY;
}

ImGuiLayer::~ImGuiLayer()
{
    Shutdown();
}

bool ImGuiLayer::Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& backbufferPass, SDL_Window* window)
{
    if(m_initialized)
    {
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    if(!m_platform.Init(window))
    {
        ImGui::DestroyContext();
        return false;
    }

    if(!m_renderer.Init(context, device, backbufferPass))
    {
        m_platform.Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    m_initialized = true;
    return true;
}

void ImGuiLayer::ProcessEvent(const SDL_Event& event)
{
    if(m_initialized)
    {
        m_platform.ProcessEvent(event);
    }
}

void ImGuiLayer::NewFrame()
{
    if(!m_initialized)
    {
        return;
    }
    m_renderer.NewFrame();
    m_platform.NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::Render(VkCommandBuffer cmd)
{
    if(!m_initialized || cmd == VK_NULL_HANDLE)
    {
        return;
    }
    ImGui::Render();
    m_renderer.Render(cmd);
}

void ImGuiLayer::Shutdown()
{
    if(!m_initialized)
    {
        return;
    }
    m_hitRegions.clear();
    m_renderer.Shutdown();
    m_platform.Shutdown();
    ImGui::DestroyContext();
    m_initialized = false;
}

void ImGuiLayer::SetHitRegions(std::vector<UiRect> regions)
{
    m_hitRegions = std::move(regions);
}

bool ImGuiLayer::CaptureKeyboard() const
{
    return m_initialized && ImGui::GetIO().WantCaptureKeyboard;
}

bool ImGuiLayer::CaptureMouse() const
{
    return m_initialized && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::CaptureTouch(uint64_t, glm::vec2 position) const
{
    if(!m_initialized)
    {
        return false;
    }
    for(const UiRect& region : m_hitRegions)
    {
        if(region.Contains(position))
        {
            return true;
        }
    }
    return false;
}

}  // namespace spark::ui
