#include "sdl_window.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <utils/log.h>

namespace spark::application {

SDLWindow::SDLWindow(SDL_Window* window)
    : m_window(window)
{
}

SDLWindow::~SDLWindow()
{
    if(m_window != nullptr)
    {
        SDL_DestroyWindow(m_window);
        m_window = nullptr;
    }
}

void* SDLWindow::GetNativeWindow() const
{
    if(m_window == nullptr)
    {
        return nullptr;
    }

    const SDL_PropertiesID props = SDL_GetWindowProperties(m_window);
#if defined(_WIN32)
    return SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(__ANDROID__)
    return SDL_GetPointerProperty(props, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr);
#else
    return m_window;
#endif
}

void SDLWindow::SetTitle(const char* title)
{
    if(m_window == nullptr || title == nullptr)
    {
        return;
    }
    if(!SDL_SetWindowTitle(m_window, title))
    {
        SPARK_LOG_ERROR("[Application] SDL_SetWindowTitle failed: {}", SDL_GetError());
    }
}

void SDLWindow::GetSize(uint32_t& width, uint32_t& height) const
{
    int w = 0;
    int h = 0;
    if(m_window != nullptr)
    {
        SDL_GetWindowSize(m_window, &w, &h);
    }
    width  = static_cast<uint32_t>(w);
    height = static_cast<uint32_t>(h);
}

bool SDLWindow::ShouldResize() const
{
    return m_shouldResize;
}

void SDLWindow::NotifySwapChainSize(uint32_t width, uint32_t height)
{
    (void)width;
    (void)height;
    m_shouldResize = false;
}

bool SDLWindow::IsAlive() const
{
    return m_alive;
}

std::vector<std::string> SDLWindow::GetVulkanInstanceExtensions() const
{
    uint32_t           count      = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    if(extensions == nullptr || count == 0)
    {
        SPARK_LOG_ERROR("[Application] SDL_Vulkan_GetInstanceExtensions returned no extensions: {}", SDL_GetError());
        return {};
    }
    return {extensions, extensions + count};
}

std::vector<std::string> SDLWindow::GetVulkanDeviceExtensions() const
{
    return {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
}

VkSurfaceKHR SDLWindow::CreateVulkanSurface(VkInstance instance)
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if(!SDL_Vulkan_CreateSurface(m_window, instance, nullptr, &surface))
    {
        SPARK_LOG_ERROR("[Application] SDL_Vulkan_CreateSurface failed: {}", SDL_GetError());
        return VK_NULL_HANDLE;
    }
    return surface;
}

void SDLWindow::DestroyVulkanSurface(VkInstance instance, VkSurfaceKHR surface)
{
    if(instance == VK_NULL_HANDLE || surface == VK_NULL_HANDLE)
    {
        return;
    }
    SDL_Vulkan_DestroySurface(instance, surface, nullptr);
}

void SDLWindow::PollEvents(IEventDispatcher& dispatcher)
{
    SDL_Event event;
    while(SDL_PollEvent(&event))
    {
        if(event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        {
            m_alive = false;
            dispatcher.Enqueue<rhi::WindowCloseEvent>();
        }
        else if(event.type == SDL_EVENT_WINDOW_RESIZED)
        {
            m_shouldResize = true;
            dispatcher.Enqueue<rhi::WindowResizedEvent>(static_cast<uint32_t>(event.window.data1),
                                                        static_cast<uint32_t>(event.window.data2));
        }
    }
}

}  // namespace spark::application
