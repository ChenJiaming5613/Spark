#include "ui/imgui_layer.h"

#include <algorithm>
#include <vector>

#include <imgui.h>

#include "application/application.h"
#include "application/application_platform_headless.h"
#include "application/application_platform_sdl3.h"
#include "rhi/command_buffer.h"
#include "ui/imgui_platform_sdl3.h"
#include "ui/imgui_renderer.h"

namespace spark::ui {

struct ImGuiLayer::Backend
{
    struct Region
    {
        ImVec2 origin;
        ImVec2 size;
    };
    application::Application&             app;
    application::ApplicationPlatformSDL3& window;
    ImGuiPlatformSDL3                     platform;
    ImGuiRenderer                         renderer;
    std::vector<Region>                   regions;

    Backend(application::Application& app, application::ApplicationPlatformSDL3& window)
        : app(app)
        , window(window)
    {
    }

    bool Hit(math::vec2 p) const
    {
        return std::any_of(regions.begin(), regions.end(), [p](const Region& region) {
            const auto& [origin, size] = region;
            return p.x >= origin.x && p.y >= origin.y && p.x < origin.x + size.x && p.y < origin.y + size.y;
        });
    }
};

ImGuiLayer::ImGuiLayer() = default;

ImGuiLayer::~ImGuiLayer()
{
    Shutdown();
}

bool ImGuiLayer::Init(application::Application& app, const rhi::RenderPassInfo& pass)
{
    if(m_backend || ImGui::GetCurrentContext())
        return false;
    auto& wsi    = app.GetWSI();
    auto* window = dynamic_cast<application::ApplicationPlatformSDL3*>(&wsi.GetWSIPlatform());
    if(!window)
        return dynamic_cast<application::ApplicationPlatformHeadless*>(&wsi.GetWSIPlatform()) != nullptr;

    auto backend = std::make_unique<Backend>(app, *window);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    if(!backend->platform.Init(window->GetSdlWindow()) || !backend->renderer.Init(wsi.GetContext(), wsi.GetDevice(), pass))
    {
        backend.reset();
        ImGui::DestroyContext();
        return false;
    }

    m_backend = std::move(backend);
    // The layer owns this context and reserves its user pointer for panel registration.
    ImGui::GetIO().UserData = m_backend.get();
    window->SetNativeEventCallback([this](const SDL_Event& event) { m_backend->platform.ProcessEvent(event); });
    app.SetInputFilter(this);
    return true;
}

void ImGuiLayer::Shutdown()
{
    if(!m_backend)
        return;
    m_backend->app.SetInputFilter(nullptr);
    m_backend->window.ClearNativeEventCallback();
    ImGui::GetIO().UserData = nullptr;
    // Destruction order is renderer, platform, then the context.
    m_backend.reset();
    ImGui::DestroyContext();
}

bool ImGuiLayer::UsesTouch() const
{
#if defined(__ANDROID__)
    return IsInitialized();
#else
    return false;
#endif
}

void ImGuiLayer::NewFrame()
{
    if(!m_backend)
        return;
    m_backend->regions.clear();
    m_backend->renderer.NewFrame();
    m_backend->platform.NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::RegisterCurrentWindow()
{
    auto* backend = static_cast<Backend*>(ImGui::GetIO().UserData);
    if(backend)
        backend->regions.push_back({ImGui::GetWindowPos(), ImGui::GetWindowSize()});
}

void ImGuiLayer::Render(rhi::CommandBuffer& cmd)
{
    if(!m_backend)
        return;
    ImGui::Render();
    m_backend->renderer.Render(cmd.GetCommandBuffer());
}

bool ImGuiLayer::CaptureKeyboard() const
{
    return m_backend && ImGui::GetIO().WantCaptureKeyboard;
}

bool ImGuiLayer::CaptureMouse() const
{
    return m_backend && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::CaptureMouseAt(math::vec2 position) const
{
    if(!m_backend)
        return false;
    if(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || m_backend->Hit(position))
        return true;
    // When the last cursor position is over a registered panel, its hover
    // flag alone must not capture an earlier press outside that panel.
    const auto cursor = ImGui::GetIO().MousePos;
    return CaptureMouse() && (ImGui::IsAnyItemActive() || !m_backend->Hit({cursor.x, cursor.y}));
}

bool ImGuiLayer::CaptureTouch(uint64_t, math::vec2 position) const
{
    return m_backend && (m_backend->Hit(position) || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup));
}

}  // namespace spark::ui
