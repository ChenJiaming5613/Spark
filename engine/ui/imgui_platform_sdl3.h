#pragma once

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace spark::ui {

// Owns the upstream ImGui SDL3 backend. Kept private to spark_ui: SDL3 headers
// never appear in the public ImGuiLayer header.
class ImGuiPlatformSDL3
{
public:
    ImGuiPlatformSDL3() = default;
    ~ImGuiPlatformSDL3();
    ImGuiPlatformSDL3(const ImGuiPlatformSDL3&)            = delete;
    ImGuiPlatformSDL3& operator=(const ImGuiPlatformSDL3&) = delete;

    [[nodiscard]] bool Init(SDL_Window* window);
    void               ProcessEvent(const SDL_Event& event);
    void               NewFrame();
    void               Shutdown();
    [[nodiscard]] bool IsInitialized() const { return m_initialized; }

private:
    bool m_initialized = false;
};

}  // namespace spark::ui
