#pragma once

#include "application/application.h"
#include "rhi/render_pass.h"
#include "ui/imgui_layer.h"

namespace spark::sample {

// Sets the touch/mouse-emulation hints before SDL_Init. Implemented in the
// SDL3 integration unit so sample main never includes SDL headers.
void ConfigureTouchHints();

// Wires ImGui to the application: single native-event callback on the SDL3
// platform and ImGuiLayer as the InputFilter. Headless is a no-op. Keeps SDL3
// types out of sample main. Shutdown is idempotent and unhooks in reverse order.
class UiIntegration
{
public:
    UiIntegration() = default;
    ~UiIntegration();
    UiIntegration(const UiIntegration&)            = delete;
    UiIntegration& operator=(const UiIntegration&) = delete;

    // Returns false on failure and leaves everything unhooked.
    [[nodiscard]] bool Init(application::Application& app, const rhi::RenderPassInfo& backbufferPass);

    void                          Shutdown();
    [[nodiscard]] bool            IsInitialized() const { return m_layer.IsInitialized(); }
    [[nodiscard]] ui::ImGuiLayer& GetLayer() { return m_layer; }

private:
    application::Application* m_app = nullptr;
    ui::ImGuiLayer            m_layer;
};

}  // namespace spark::sample
