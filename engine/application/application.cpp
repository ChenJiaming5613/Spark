#include "application.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

#include <cstdio>

namespace spark::application {
namespace {

class SDLWindow final : public IWindow
{
public:
    explicit SDLWindow(SDL_Window* window)
        : m_window(window)
    {
    }

    ~SDLWindow() override
    {
        if(m_window != nullptr)
        {
            SDL_DestroyWindow(m_window);
        }
    }

    void* CreateVulkanSurface(void* instance) override
    {
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if(!SDL_Vulkan_CreateSurface(m_window, reinterpret_cast<VkInstance>(instance), nullptr, &surface))
        {
            fprintf(stderr, "[Application] SDL_Vulkan_CreateSurface failed: %s\n", SDL_GetError());
            return nullptr;
        }
        return reinterpret_cast<void*>(surface);
    }

    void* GetNativeHandle() const override { return m_window; }

    void GetSize(uint32_t& width, uint32_t& height) const override
    {
        int w = 0;
        int h = 0;
        SDL_GetWindowSize(m_window, &w, &h);
        width  = static_cast<uint32_t>(w);
        height = static_cast<uint32_t>(h);
    }

private:
    SDL_Window* m_window;
};

}  // namespace

void Initialize()
{
    SDL_SetAppMetadata("Spark Sandbox", "1.0", "com.jiamingchen.sparksandbox");
    if(!SDL_Init(SDL_INIT_VIDEO))
    {
        fprintf(stderr, "[Application] SDL_Init failed: %s\n", SDL_GetError());
    }
}

void Shutdown()
{
    SDL_Quit();
}

WindowHandle CreateWindow(const WindowDesc& desc)
{
    const SDL_WindowFlags flags = desc.enableVulkan ? SDL_WINDOW_VULKAN : SDL_WindowFlags{0};
    SDL_Window* window = SDL_CreateWindow(desc.title, static_cast<int>(desc.width), static_cast<int>(desc.height), flags);
    if(window == nullptr)
    {
        fprintf(stderr, "[Application] SDL_CreateWindow failed: %s\n", SDL_GetError());
        return nullptr;
    }
    return std::make_shared<SDLWindow>(window);
}

void PollEvents(const std::function<void(const Event&)>& handler)
{
    SDL_Event event;
    while(SDL_PollEvent(&event))
    {
        if(event.type == SDL_EVENT_QUIT)
        {
            handler(Event{EventType::eQuit, 0, 0});
        }
        else if(event.type == SDL_EVENT_WINDOW_RESIZED)
        {
            handler(Event{EventType::eWindowResized, static_cast<uint32_t>(event.window.data1),
                          static_cast<uint32_t>(event.window.data2)});
        }
    }
}

}  // namespace spark::application
