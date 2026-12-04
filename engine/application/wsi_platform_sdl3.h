#pragma once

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
    bool                     ShouldResize() const override { return m_resizeRequested; }
    void                     NotifyCurrentSwapchainDimensions(uint32_t width, uint32_t height) override;

private:
    SDL_Window* m_window          = nullptr;
    uint32_t    m_width           = 0;
    uint32_t    m_height          = 0;
    uint32_t    m_swapchainWidth  = 0;
    uint32_t    m_swapchainHeight = 0;
    bool        m_resizeRequested = false;
};

}  // namespace spark::application