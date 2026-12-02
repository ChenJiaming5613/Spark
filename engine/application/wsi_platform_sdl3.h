#pragma once

#include "rhi/wsi.h"

#include <string>

class SDL_Window;

namespace spark::application {

class WSIPlatformSDL3 : public rhi::WSIPlatform
{
public:
    ~WSIPlatformSDL3();
    bool                     Init(const std::string& title, uint32_t width, uint32_t height);
    VkSurfaceKHR             CreateSurface(VkInstance instance) override;
    std::vector<const char*> GetInstanceExtensions() override;

private:
    SDL_Window* m_window = nullptr;
    uint32_t    m_width  = 0;
    uint32_t    m_height = 0;
};

}  // namespace spark::application