#include "ui_integration.h"

#include "application/run_config.h"
#include "application/wsi_platform_sdl3.h"

#include <SDL3/SDL.h>

namespace spark::sample {

void ConfigureTouchHints()
{
#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");  // keep touch -> mouse so ImGui receives taps
#else
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");  // desktop: touch must not masquerade as mouse
#endif
}

UiIntegration::~UiIntegration()
{
    Shutdown();
}

bool UiIntegration::Init(application::Application& app, const rhi::RenderPassInfo& backbufferPass)
{
    Shutdown();

    // One checked platform identification; headless skips UI entirely.
    auto* sdl3 = dynamic_cast<application::ApplicationPlatformSDL3*>(&app.GetWSI().GetWSIPlatform());
    if(!sdl3)
    {
        return true;
    }

    if(!m_layer.Init(app.GetWSI().GetContext(), app.GetWSI().GetDevice(), backbufferPass, sdl3->GetSdlWindow()))
    {
        return false;
    }

    ui::ImGuiLayer* layer = &m_layer;
    sdl3->SetNativeEventCallback([layer](const SDL_Event& event) { layer->ProcessEvent(event); });
    app.SetInputFilter(layer);
    m_app = &app;
    return true;
}

void UiIntegration::Shutdown()
{
    if(!m_app)
    {
        m_layer.Shutdown();
        return;
    }

    // Detach first: no native event or filter may reach the layer while its
    // GPU resources are being torn down.
    m_app->SetInputFilter(nullptr);
    if(auto* sdl3 = dynamic_cast<application::ApplicationPlatformSDL3*>(&m_app->GetWSI().GetWSIPlatform()))
    {
        sdl3->ClearNativeEventCallback();
    }
    m_app = nullptr;
    // The caller must have waited for in-flight GPU work before this point.
    m_layer.Shutdown();
}

}  // namespace spark::sample
