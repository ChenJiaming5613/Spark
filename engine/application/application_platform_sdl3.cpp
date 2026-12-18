#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include "application_platform_sdl3.h"

#include "base/log.h"
#include "input_sdl3.h"

namespace spark::application {

ApplicationPlatform::ApplicationPlatform()
    : m_impl(std::make_unique<Impl>())
{
}

ApplicationPlatform::~ApplicationPlatform()
{
    if(m_impl->window != nullptr)
    {
        if(m_impl->relativeEnabled)
            SDL_SetWindowRelativeMouseMode(m_impl->window, false);
        SDL_DestroyWindow(m_impl->window);
    }
    if(m_impl->initialized)
        SDL_Quit();
}

bool ApplicationPlatform::Init(const std::string& title, uint32_t width, uint32_t height)
{
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    // Keep touch-to-mouse events for ImGui. InputTracker ignores synthetic mouse events.
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "1");
    if(!SDL_Init(SDL_INIT_VIDEO))
    {
        SPARK_LOG_ERROR("Failed to init SDL.");
        return false;
    }

    m_impl->initialized = true;
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    m_impl->window = SDL_CreateWindow(title.c_str(), static_cast<int>(width), static_cast<int>(height),
                                      SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);
    if(m_impl->window == nullptr)
    {
        SPARK_LOG_ERROR("Failed to create SDL window.");
        return false;
    }

    int   count   = 0;
    auto* devices = SDL_GetTouchDevices(&count);
    for(int i = 0; devices && i < count; ++i)
        m_impl->prefersTouch |= SDL_GetTouchDeviceType(devices[i]) == SDL_TOUCH_DEVICE_DIRECT;
    SDL_free(devices);

    m_width                 = width;
    m_height                = height;
    m_impl->resizeRequested = false;
    m_impl->relativeEnabled = false;
    return true;
}

void ApplicationPlatform::SyncInitialState()
{
    if(!m_inputTracker)
    {
        return;
    }
    // WSI initialization may poll before the first business frame. Seed the
    // initial focused state and logical window size directly; BeginFrame then
    // drops any stale gestures polled during that window.
    int width = 0, height = 0;
    if(SDL_GetWindowSize(m_impl->window, &width, &height))
    {
        m_width  = static_cast<uint32_t>(width);
        m_height = static_cast<uint32_t>(height);
    }
    m_inputTracker->SeedWindowState(SDL_GetKeyboardFocus() == m_impl->window,
                                    math::vec2{static_cast<float>(m_width), static_cast<float>(m_height)});
}

bool ApplicationPlatform::PrefersTouchInput() const
{
    return m_impl->prefersTouch;
}

std::vector<const char*> ApplicationPlatform::GetDeviceExtensions()
{
    return rhi::WSIPlatform::GetDeviceExtensions();
}

bool ApplicationPlatform::PollEvents()
{
    const uint32_t ourId = m_impl->window ? SDL_GetWindowID(m_impl->window) : 0;
    // Surface suspension can last many polls. Keep only the latest size and
    // focus, and discard queued gestures before the next rendered frame.
    bool      suspended = !m_pollingFrame || (SDL_GetWindowFlags(m_impl->window) & SDL_WINDOW_MINIMIZED) != 0;
    SDL_Event event;
    while(SDL_PollEvent(&event))
    {
        if(event.type == SDL_EVENT_WINDOW_MINIMIZED && ourId != 0 && event.window.windowID == ourId)
            suspended = true;
        const bool windowEvent = event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST;
        // Do not fill ImGui's input queue with stale motion while no frames run.
        if(suspended && !windowEvent && event.type != SDL_EVENT_QUIT)
            continue;
        if(m_impl->nativeCallback)
            m_impl->nativeCallback(event);

        const bool alive = TranslateSdlEvent(event, *m_inputTracker, m_width, m_height, ourId);
        if(!alive)
        {
            m_closeRequested = true;
            if(m_impl->relativeEnabled)
                SetRelativeMouseMode(false);
            return false;
        }

        // Focus loss must immediately release the real mouse lock. The tracker
        // handles releasing held business state and publishing the event.
        if(event.type == SDL_EVENT_WINDOW_FOCUS_LOST && (ourId == 0 || event.window.windowID == ourId))
        {
            if(m_impl->relativeEnabled)
                SetRelativeMouseMode(false);
        }

        if(event.type == SDL_EVENT_WINDOW_RESIZED && (ourId == 0 || event.window.windowID == ourId))
        {
            const uint32_t width  = static_cast<uint32_t>(event.window.data1);
            const uint32_t height = static_cast<uint32_t>(event.window.data2);
            if(width != m_width || height != m_height)
            {
                int   count   = 0;
                auto* devices = SDL_GetTouchDevices(&count);
                for(int i = 0; devices && i < count; ++i)
                    m_impl->prefersTouch |= SDL_GetTouchDeviceType(devices[i]) == SDL_TOUCH_DEVICE_DIRECT;
                SDL_free(devices);

                m_width                 = width;
                m_height                = height;
                m_impl->resizeRequested = true;
            }
        }
    }
    if(suspended)
    {
        if(m_impl->relativeEnabled)
            SetRelativeMouseMode(false);
        m_inputTracker->ResetPendingWindowState(SDL_GetKeyboardFocus() == m_impl->window
                                                    && !(SDL_GetWindowFlags(m_impl->window) & SDL_WINDOW_MINIMIZED),
                                                m_width, m_height);
    }
    return true;
}

bool ApplicationPlatform::SetRelativeMouseMode(bool enabled)
{
    if(m_impl->window == nullptr)
        return !enabled;
    if(enabled == m_impl->relativeEnabled)
        return true;

    const bool result = SDL_SetWindowRelativeMouseMode(m_impl->window, enabled);
    if(!result)
        SPARK_LOG_ERROR("Failed to {} relative mouse mode.", enabled ? "enable" : "disable");

    m_impl->relativeEnabled = SDL_GetWindowRelativeMouseMode(m_impl->window);
    if(m_inputTracker)
        m_inputTracker->SetRelativeMouseEnabled(m_impl->relativeEnabled);
    return result && m_impl->relativeEnabled == enabled;
}

bool ApplicationPlatform::ConsumeResizeRequest()
{
    const bool requested    = m_impl->resizeRequested;
    m_impl->resizeRequested = false;
    return requested;
}

VkSurfaceKHR ApplicationPlatform::CreateSurface(VkInstance instance)
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if(!SDL_Vulkan_CreateSurface(m_impl->window, instance, nullptr, &surface))
    {
        SPARK_LOG_ERROR("Failed to create SDL surface.");
        return VK_NULL_HANDLE;
    }
    return surface;
}

std::vector<const char*> ApplicationPlatform::GetInstanceExtensions()
{
    uint32_t           count      = 0;
    char const* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    if(!extensions || !count)
        return {};
    return {extensions, extensions + count};
}

}  // namespace spark::application
