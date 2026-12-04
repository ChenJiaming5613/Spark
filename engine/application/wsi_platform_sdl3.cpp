#include "wsi_platform_sdl3.h"

#include "utils/log.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

namespace spark::application {

WSIPlatformSDL3::~WSIPlatformSDL3()
{
    if(m_window != nullptr)
    {
        SDL_DestroyWindow(m_window);
    }

    SDL_Quit();
}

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

    m_width           = width;
    m_height          = height;
    m_swapchainWidth  = 0;
    m_swapchainHeight = 0;
    m_resizeRequested = false;
    return true;
}

bool WSIPlatformSDL3::PollEvents()
{
    SDL_Event event;
    while(SDL_PollEvent(&event))
    {
        if(event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        {
            return false;
        }

        const bool isResizeEvent = event.type == SDL_EVENT_WINDOW_RESIZED;
        if(isResizeEvent && m_window != nullptr && event.window.windowID == SDL_GetWindowID(m_window))
        {
            const uint32_t width  = static_cast<uint32_t>(event.window.data1);
            const uint32_t height = static_cast<uint32_t>(event.window.data2);
            if(width != m_width || height != m_height)
            {
                m_width           = width;
                m_height          = height;
                m_resizeRequested = true;
            }
        }
    }

    return true;
}

void WSIPlatformSDL3::NotifyCurrentSwapchainDimensions(uint32_t width, uint32_t height)
{
    m_swapchainWidth  = width;
    m_swapchainHeight = height;
    m_resizeRequested = false;
}

VkSurfaceKHR WSIPlatformSDL3::CreateSurface(VkInstance instance)
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if(!SDL_Vulkan_CreateSurface(m_window, instance, nullptr, &surface))
    {
        SPARK_LOG_ERROR("Failed to create SDL surface.");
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