#include "ui/imgui_platform_sdl3.h"

#include "base/log.h"

#include <SDL3/SDL_video.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

namespace spark::ui {

ImGuiPlatformSDL3::~ImGuiPlatformSDL3()
{
    Shutdown();
}

bool ImGuiPlatformSDL3::Init(SDL_Window* window)
{
    if(m_initialized || window == nullptr)
    {
        return false;
    }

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
        SPARK_LOG_ERROR("Failed to initialize ImGui SDL3 backend.");
        return false;
    }
    m_initialized = true;
    return true;
}

void ImGuiPlatformSDL3::ProcessEvent(const SDL_Event& event)
{
    if(m_initialized)
    {
        ImGui_ImplSDL3_ProcessEvent(&event);
    }
}

void ImGuiPlatformSDL3::NewFrame()
{
    if(m_initialized)
    {
        ImGui_ImplSDL3_NewFrame();
    }
}

void ImGuiPlatformSDL3::Shutdown()
{
    if(m_initialized)
    {
        ImGui_ImplSDL3_Shutdown();
        m_initialized = false;
    }
}

}  // namespace spark::ui
