#pragma once

#include "application/window_input.h"
#include "rhi/wsi.h"

#include <functional>
#include <string>

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace spark::application {

class WSIPlatformSDL3 : public rhi::WSIPlatform
{
public:
    ~WSIPlatformSDL3() override;
    bool                     Init(const std::string& title, uint32_t width, uint32_t height) override;
    bool                     PollEvents() override;
    VkSurfaceKHR             CreateSurface(VkInstance instance) override;
    std::vector<const char*> GetInstanceExtensions() override;
    uint32_t                 GetSurfaceWidth() override { return m_width; }
    uint32_t                 GetSurfaceHeight() override { return m_height; }
    bool                     ConsumeResizeRequest() override;

    [[nodiscard]] WindowInput GetWindowInput() const { return m_input; }
    [[nodiscard]] SDL_Window* GetSdlWindow() const { return m_window; }
    bool                      SetRelativeMouseMode(bool enabled);

    // Returns true when the window-point position is over a UI element that should swallow touch input.
    using UiHitTest = std::function<bool(float x, float y)>;
    void SetUiHitTest(UiHitTest hitTest) { m_uiHitTest = std::move(hitTest); }

protected:
    // Called for every SDL event before the built-in input handling. Derived platforms can forward events to UI backends.
    virtual void OnSdlEvent(const SDL_Event&) {}

private:
    [[nodiscard]] bool IsOurWindow(uint32_t windowId) const;
    void               ClearMouseDeltas();
    void               ClearTouchDeltas();
    void               ResetTouches();
    TouchPoint*        FindTouch(uint32_t fingerId);

    SDL_Window* m_window          = nullptr;
    uint32_t    m_width           = 0;
    uint32_t    m_height          = 0;
    bool        m_resizeRequested = false;
    WindowInput m_input;
    UiHitTest   m_uiHitTest;
};

}  // namespace spark::application
