#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include "application_platform_sdl3.h"

#include "base/log.h"
#include "input_sdl3.h"

#include <utility>

namespace spark::application {

ApplicationPlatformSDL3::~ApplicationPlatformSDL3()
{
    if(m_window != nullptr)
    {
        if(m_relativeEnabled)
            SDL_SetWindowRelativeMouseMode(m_window, false);
        SDL_DestroyWindow(m_window);
    }
    SDL_Quit();
}

bool ApplicationPlatformSDL3::Init(const std::string& title, uint32_t width, uint32_t height)
{
#if defined(__ANDROID__)
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
#else
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
#endif
    if(!SDL_Init(SDL_INIT_VIDEO))
    {
        SPARK_LOG_ERROR("Failed to init SDL.");
        return false;
    }

    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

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
    m_resizeRequested = false;
    m_relativeEnabled = false;
    return true;
}

void ApplicationPlatformSDL3::SyncInitialState()
{
    if(!m_inputTracker)
    {
        return;
    }
    // WSI initialization may poll before the first business frame. Seed the
    // initial focused state and logical window size directly; BeginFrame then
    // drops any stale gestures polled during that window.
    int width = 0, height = 0;
    if(SDL_GetWindowSize(m_window, &width, &height))
    {
        m_width  = static_cast<uint32_t>(width);
        m_height = static_cast<uint32_t>(height);
    }
    m_inputTracker->SeedWindowState(SDL_GetKeyboardFocus() == m_window,
                                    math::vec2{static_cast<float>(m_width), static_cast<float>(m_height)});
}

bool ApplicationPlatformSDL3::IsOurWindow(uint32_t windowId) const
{
    return m_window != nullptr && windowId == SDL_GetWindowID(m_window);
}

void ApplicationPlatformSDL3::SetNativeEventCallback(NativeEventCallback callback)
{
    m_nativeCallback = std::move(callback);
}

void ApplicationPlatformSDL3::ClearNativeEventCallback()
{
    m_nativeCallback = nullptr;
}

bool ApplicationPlatformSDL3::PollEvents()
{
    const uint32_t ourId = m_window ? SDL_GetWindowID(m_window) : 0;
    // Surface suspension can last many polls. Keep only the latest size and
    // focus, and discard queued gestures before the next rendered frame.
    bool      suspended = !m_pollingFrame || (SDL_GetWindowFlags(m_window) & SDL_WINDOW_MINIMIZED) != 0;
    SDL_Event event;
    while(SDL_PollEvent(&event))
    {
        if(event.type == SDL_EVENT_WINDOW_MINIMIZED && IsOurWindow(event.window.windowID))
            suspended = true;
        const bool windowEvent = event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST;
        // Do not fill ImGui's input queue with stale motion while no frames run.
        if(suspended && !windowEvent && event.type != SDL_EVENT_QUIT)
            continue;
        if(m_nativeCallback)
            m_nativeCallback(event);

        const bool alive = TranslateSdlEvent(event, *m_inputTracker, m_width, m_height, ourId);
        if(!alive)
        {
            m_closeRequested = true;
            if(m_relativeEnabled)
                SetRelativeMouseMode(false);
            return false;
        }

        // Focus loss must immediately release the real mouse lock. The tracker
        // handles releasing held business state and publishing the event.
        if(event.type == SDL_EVENT_WINDOW_FOCUS_LOST && (ourId == 0 || event.window.windowID == ourId))
        {
            if(m_relativeEnabled)
                SetRelativeMouseMode(false);
        }

        if(event.type == SDL_EVENT_WINDOW_RESIZED && (ourId == 0 || event.window.windowID == ourId))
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
    if(suspended)
    {
        if(m_relativeEnabled)
            SetRelativeMouseMode(false);
        m_inputTracker->ResetPendingWindowState(
            SDL_GetKeyboardFocus() == m_window && !(SDL_GetWindowFlags(m_window) & SDL_WINDOW_MINIMIZED), m_width, m_height);
    }
    return true;
}

bool ApplicationPlatformSDL3::SetRelativeMouseMode(bool enabled)
{
    if(m_window == nullptr)
        return !enabled;
    if(enabled == m_relativeEnabled)
        return true;

    const bool result = SDL_SetWindowRelativeMouseMode(m_window, enabled);
    if(!result)
        SPARK_LOG_ERROR("Failed to {} relative mouse mode.", enabled ? "enable" : "disable");

    m_relativeEnabled = SDL_GetWindowRelativeMouseMode(m_window);
    if(m_inputTracker)
        m_inputTracker->SetRelativeMouseEnabled(m_relativeEnabled);
    return result && m_relativeEnabled == enabled;
}

bool ApplicationPlatformSDL3::ConsumeResizeRequest()
{
    const bool requested = m_resizeRequested;
    m_resizeRequested    = false;
    return requested;
}

VkSurfaceKHR ApplicationPlatformSDL3::CreateSurface(VkInstance instance)
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if(!SDL_Vulkan_CreateSurface(m_window, instance, nullptr, &surface))
    {
        SPARK_LOG_ERROR("Failed to create SDL surface.");
        return VK_NULL_HANDLE;
    }
    return surface;
}

std::vector<const char*> ApplicationPlatformSDL3::GetInstanceExtensions()
{
    uint32_t           count      = 0;
    char const* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    return {extensions, extensions + count};
}

}  // namespace spark::application
