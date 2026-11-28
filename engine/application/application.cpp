#include "application.h"
#include "sdl_window.h"

#include <SDL3/SDL.h>
#include <utils/log.h>

namespace spark::application {

void Initialize()
{
    InitializeLog();
    SDL_SetAppMetadata("Spark Sandbox", "1.0", "com.jiamingchen.sparksandbox");
    if(!SDL_Init(SDL_INIT_VIDEO))
    {
        SPARK_LOG_ERROR("[Application] SDL_Init failed: {}", SDL_GetError());
    }
}

void Shutdown()
{
    SDL_Quit();
    ShutdownLog();
}

rhi::WindowHandle CreateAppWindow(const WindowDesc& desc)
{
    const SDL_WindowFlags flags = desc.enableVulkan ? SDL_WINDOW_VULKAN : SDL_WindowFlags{0};
    SDL_Window* window = SDL_CreateWindow(desc.title, static_cast<int>(desc.width), static_cast<int>(desc.height), flags);
    if(window == nullptr)
    {
        SPARK_LOG_ERROR("[Application] SDL_CreateWindow failed: {}", SDL_GetError());
        return nullptr;
    }
    return std::make_shared<SDLWindow>(window);
}

void PollEvents(const rhi::WindowHandle& window, IEventDispatcher& dispatcher)
{
    if(window)
    {
        window->PollEvents(dispatcher);
    }
}

}  // namespace spark::application
