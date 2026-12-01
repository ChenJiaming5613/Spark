#pragma once

#include "rhi/wsi.h"

#include <string>

class SDL_Window;

namespace spark::application {

class WSIPlatformSDL3 : public rhi::WSIPlatform
{
public:
    bool                     Init(const std::string& title, uint32_t width, uint32_t height);
    VkSurfaceKHR             CreateSurface(VkInstance instance, VkPhysicalDevice physicalDevice) override;
    std::vector<const char*> GetInstanceExtensions() override;

private:
    SDL_Window* m_window = nullptr;
    uint32_t    m_width  = 0;
    uint32_t    m_height = 0;
};

}  // namespace spark::application