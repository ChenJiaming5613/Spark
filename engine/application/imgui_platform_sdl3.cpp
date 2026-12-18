#include "application/imgui_platform_sdl3.h"

#include <SDL3/SDL_video.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include "application/application.h"
#include "application/application_platform_sdl3.h"
#include "base/log.h"

namespace spark::application {

ImGuiPlatformSDL3::ImGuiPlatformSDL3(Application& app)
    : m_app(app)
{
}

ImGuiPlatformSDL3::~ImGuiPlatformSDL3()
{
    Shutdown();
}

bool ImGuiPlatformSDL3::Init()
{
    if(m_initialized)
        return false;

    m_windowPlatform = dynamic_cast<ApplicationPlatformSDL3*>(&m_app.GetWSI().GetWSIPlatform());
    m_window         = m_windowPlatform ? m_windowPlatform->GetSdlWindow() : nullptr;
    if(!m_window)
    {
        SPARK_LOG_ERROR("ImGui SDL3 platform requires an initialized window.");
        return false;
    }

    const float displayScale = SDL_GetWindowDisplayScale(m_window);
    if(displayScale > 0.F)
    {
        ImGui::GetStyle().ScaleAllSizes(displayScale);
        ImGui::GetStyle().FontScaleDpi = displayScale;
    }
#if defined(__ANDROID__)
    ImGui::GetStyle().TouchExtraPadding = ImVec2(4.F, 4.F);
#endif

    if(!ImGui_ImplSDL3_InitForVulkan(m_window))
    {
        SPARK_LOG_ERROR("Failed to initialize ImGui SDL3 backend.");
        m_windowPlatform = nullptr;
        m_window         = nullptr;
        return false;
    }
    m_initialized = true;
    return true;
}

void ImGuiPlatformSDL3::ProcessEvent(const SDL_Event& event)
{
    if(m_initialized)
        ImGui_ImplSDL3_ProcessEvent(&event);
}

void ImGuiPlatformSDL3::NewFrame()
{
    if(m_initialized)
        ImGui_ImplSDL3_NewFrame();
}

void ImGuiPlatformSDL3::AttachInput(const event::InputFilter& filter)
{
    if(!m_initialized || m_inputAttached || !m_windowPlatform)
        return;

    // The callback is cleared by DetachInput/Shutdown before this object dies.
    m_windowPlatform->SetNativeEventCallback([this](const SDL_Event& event) { ProcessEvent(event); });
    m_app.SetInputFilter(&filter);
    m_inputAttached = true;
}

void ImGuiPlatformSDL3::DetachInput()
{
    if(!m_inputAttached)
        return;
    m_inputAttached = false;
    m_app.SetInputFilter(nullptr);
    if(m_windowPlatform)
        m_windowPlatform->ClearNativeEventCallback();
}

bool ImGuiPlatformSDL3::UsesTouch() const
{
#if defined(__ANDROID__)
    return m_initialized;
#else
    return false;
#endif
}

void ImGuiPlatformSDL3::Shutdown()
{
    DetachInput();
    if(m_initialized)
    {
        ImGui_ImplSDL3_Shutdown();
        m_initialized = false;
    }
    m_windowPlatform = nullptr;
    m_window         = nullptr;
}

}  // namespace spark::application
