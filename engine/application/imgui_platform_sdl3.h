#pragma once

#include "render/ui/imgui_platform.h"

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace spark::application {

class Application;
class ApplicationPlatformSDL3;

// Owns the upstream ImGui SDL3 backend and the input wiring. Borrows the
// Application for event/filter registration. Addresses must stay stable.
class ImGuiPlatformSDL3 final : public render::ImGuiPlatform
{
public:
    explicit ImGuiPlatformSDL3(Application& app);
    ~ImGuiPlatformSDL3() override;

    [[nodiscard]] bool Init() override;
    void               NewFrame() override;
    void               AttachInput(const event::InputFilter& filter) override;
    void               DetachInput() override;
    [[nodiscard]] bool UsesTouch() const override;
    void               Shutdown() override;

    [[nodiscard]] SDL_Window* GetSdlWindow() const { return m_window; }

private:
    void ProcessEvent(const SDL_Event& event);

    Application&             m_app;
    ApplicationPlatformSDL3* m_windowPlatform = nullptr;
    SDL_Window*              m_window         = nullptr;
    bool                     m_initialized    = false;
    bool                     m_inputAttached  = false;
};

}  // namespace spark::application
