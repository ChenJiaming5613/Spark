#pragma once

#include "application/window_input.h"
#include "rhi/wsi.h"

#include <string>

class SDL_Window;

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
    bool                      SetRelativeMouseMode(bool enabled);

private:
    [[nodiscard]] bool IsOurWindow(uint32_t windowId) const;
    void               ClearMouseDeltas();

    SDL_Window* m_window          = nullptr;
    uint32_t    m_width           = 0;
    uint32_t    m_height          = 0;
    bool        m_resizeRequested = false;
    WindowInput m_input;
};

}  // namespace spark::application
