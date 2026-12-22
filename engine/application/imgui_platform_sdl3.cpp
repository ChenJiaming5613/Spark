#include "application/imgui.h"

#include <SDL3/SDL_video.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include "application/application.h"
#include "application/application_platform_sdl3.h"
#include "base/log.h"

namespace spark::application {

struct ApplicationUiAccess
{
    static auto& Get(Application& app) { return *app.m_platform.m_impl; }
};

namespace {

// Owns the upstream ImGui SDL3 backend and the input wiring. Borrows the
// Application for event/filter registration. Addresses must stay stable.
class ImGuiPlatformSDL3 final : public editor::ImGuiPlatform
{
public:
    ImGuiPlatformSDL3(Application& app);
    ~ImGuiPlatformSDL3() override;

    [[nodiscard]] bool Init() override;
    void               NewFrame() override;
    void               AttachInput(const input::InputFilter& filter) override;
    void               DetachInput() override;
    void               Shutdown() override;

private:
    void ProcessEvent(const SDL_Event& event);

    Application& m_app;
    bool         m_initialized   = false;
    bool         m_inputAttached = false;
};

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

    auto* window = ApplicationUiAccess::Get(m_app).window;
    if(!window)
    {
        SPARK_LOG_ERROR("ImGui SDL3 platform requires an initialized window.");
        return false;
    }

    const float displayScale = SDL_GetWindowDisplayScale(window);
    if(displayScale > 0.F)
    {
        ImGui::GetStyle().ScaleAllSizes(displayScale);
        ImGui::GetStyle().FontScaleDpi = displayScale;
    }
    if(m_app.PrefersTouchInput())
        ImGui::GetStyle().TouchExtraPadding = ImVec2(4.F, 4.F);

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
        ImGui_ImplSDL3_ProcessEvent(&event);
}

void ImGuiPlatformSDL3::NewFrame()
{
    if(m_initialized)
        ImGui_ImplSDL3_NewFrame();
}

void ImGuiPlatformSDL3::AttachInput(const input::InputFilter& filter)
{
    if(!m_initialized || m_inputAttached)
        return;

    // The callback is cleared by DetachInput/Shutdown before this object dies.
    ApplicationUiAccess::Get(m_app).nativeCallback = [this](const SDL_Event& event) { ProcessEvent(event); };
    m_app.SetInputFilter(&filter);
    m_inputAttached = true;
}

void ImGuiPlatformSDL3::DetachInput()
{
    if(!m_inputAttached)
        return;
    m_inputAttached = false;
    m_app.SetInputFilter(nullptr);
    ApplicationUiAccess::Get(m_app).nativeCallback = nullptr;
}

void ImGuiPlatformSDL3::Shutdown()
{
    DetachInput();
    if(m_initialized)
    {
        ImGui_ImplSDL3_Shutdown();
        m_initialized = false;
    }
}

}  // namespace

bool CreateImGuiPlatform(Application& app, std::unique_ptr<editor::ImGuiPlatform>& out)
{
    if(out)
        return false;

    if(!ApplicationUiAccess::Get(app).window)
        return false;
    out = std::make_unique<ImGuiPlatformSDL3>(app);
    return true;
}

}  // namespace spark::application
