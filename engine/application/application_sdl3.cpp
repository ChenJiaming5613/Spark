#include "application_sdl3.h"

#include "utils/log.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

namespace spark::application {

bool WSIPlatformSDL3::Init(const std::string& title, uint32_t width, uint32_t height)
{
    if(!SDL_Init(SDL_INIT_VIDEO))
    {
        SPARK_LOG_ERROR("Failed to init SDL.");
        return false;
    }

    if(!SDL_Vulkan_LoadLibrary(nullptr))
    {
        SPARK_LOG_ERROR("Failed to load Vulkan library.");
        return false;
    }

    m_window = SDL_CreateWindow(title.c_str(), static_cast<int>(width), static_cast<int>(height),
                                SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
    if(m_window == nullptr)
    {
        SPARK_LOG_ERROR("Failed to create SDL window.");
        return false;
    }

    return true;
}

VkSurfaceKHR WSIPlatformSDL3::CreateSurface(VkInstance instance, VkPhysicalDevice physicalDevice)
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if(!SDL_Vulkan_CreateSurface(m_window, instance, nullptr, &surface))
    {
        return VK_NULL_HANDLE;
    }

    return surface;
}

std::vector<const char*> WSIPlatformSDL3::GetInstanceExtensions()
{
    uint32_t           count      = 0;
    char const* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    return {extensions, extensions + count};
}

}  // namespace spark::application