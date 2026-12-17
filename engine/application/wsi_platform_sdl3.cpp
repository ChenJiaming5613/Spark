#include "wsi_platform_sdl3.h"

#include "base/log.h"

#include <algorithm>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

namespace spark::application {
namespace {

Key MapScancode(SDL_Scancode scancode)
{
    switch(scancode)
    {
        case SDL_SCANCODE_W:
            return Key::W;
        case SDL_SCANCODE_A:
            return Key::A;
        case SDL_SCANCODE_S:
            return Key::S;
        case SDL_SCANCODE_D:
            return Key::D;
        case SDL_SCANCODE_Q:
            return Key::Q;
        case SDL_SCANCODE_E:
            return Key::E;
        case SDL_SCANCODE_LSHIFT:
            return Key::LeftShift;
        case SDL_SCANCODE_RSHIFT:
            return Key::RightShift;
        default:
            return Key::Count;
    }
}

}  // namespace

WSIPlatformSDL3::~WSIPlatformSDL3()
{
    if(m_window != nullptr)
    {
        if(m_input.relativeMouseEnabled)
            SDL_SetWindowRelativeMouseMode(m_window, false);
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

    m_width                 = width;
    m_height                = height;
    m_resizeRequested       = false;
    m_input                 = WindowInput{};
    m_input.keyboardFocused = true;
    return true;
}

bool WSIPlatformSDL3::IsOurWindow(uint32_t windowId) const
{
    return m_window != nullptr && windowId == SDL_GetWindowID(m_window);
}

void WSIPlatformSDL3::ClearMouseDeltas()
{
    m_input.mouseDeltaX = 0.F;
    m_input.mouseDeltaY = 0.F;
    m_input.wheelDeltaY = 0.F;
}

void WSIPlatformSDL3::ClearTouchDeltas()
{
    for(TouchPoint& touch : m_input.touches)
    {
        touch.delta   = {0.F, 0.F};
        touch.started = false;
    }
}

void WSIPlatformSDL3::ResetTouches()
{
    m_input.touches.clear();
}

TouchPoint* WSIPlatformSDL3::FindTouch(uint32_t fingerId)
{
    for(TouchPoint& touch : m_input.touches)
    {
        if(touch.id == fingerId)
            return &touch;
    }
    return nullptr;
}

bool WSIPlatformSDL3::PollEvents()
{
    m_input.rightMousePressed = false;
    ClearMouseDeltas();
    ClearTouchDeltas();

    SDL_Event event;
    while(SDL_PollEvent(&event))
    {
        OnSdlEvent(event);

        if(event.type == SDL_EVENT_QUIT)
            return false;

        if(event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
        {
            SetRelativeMouseMode(false);
            return false;
        }

        if(event.type == SDL_EVENT_WINDOW_FOCUS_GAINED)
        {
            if(IsOurWindow(event.window.windowID))
                m_input.keyboardFocused = true;
            continue;
        }

        if(event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
        {
            if(IsOurWindow(event.window.windowID))
            {
                m_input.keyboardFocused = false;
                m_input.keysDown.reset();
                m_input.rightMouseDown    = false;
                m_input.rightMousePressed = false;
                ResetTouches();
                SetRelativeMouseMode(false);
            }
            continue;
        }

        if(event.type == SDL_EVENT_WINDOW_RESIZED)
        {
            if(IsOurWindow(event.window.windowID))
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
            continue;
        }

        if(event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP)
        {
            if(!IsOurWindow(event.key.windowID))
                continue;
            const Key key = MapScancode(event.key.scancode);
            if(key != Key::Count)
            {
                const auto index = static_cast<size_t>(key);
                if(event.type == SDL_EVENT_KEY_DOWN)
                    m_input.keysDown.set(index);
                else
                    m_input.keysDown.reset(index);
            }
            continue;
        }

        if(event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION
           || event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED)
        {
            if(!IsOurWindow(event.tfinger.windowID))
                continue;
            const uint32_t fingerId = static_cast<uint32_t>(event.tfinger.fingerID);
            if(event.type == SDL_EVENT_FINGER_DOWN)
            {
                if(FindTouch(fingerId) == nullptr)
                {
                    const float x = event.tfinger.x * static_cast<float>(m_width);
                    const float y = event.tfinger.y * static_cast<float>(m_height);
                    TouchPoint  touch;
                    touch.id            = fingerId;
                    touch.position      = {x, y};
                    touch.started       = true;
                    touch.startedOverUi = m_uiHitTest ? m_uiHitTest(x, y) : false;
                    m_input.touches.push_back(touch);
                }
            }
            else if(event.type == SDL_EVENT_FINGER_MOTION)
            {
                if(TouchPoint* touch = FindTouch(fingerId))
                {
                    touch->position = {event.tfinger.x * static_cast<float>(m_width), event.tfinger.y * static_cast<float>(m_height)};
                    touch->delta += glm::vec2{event.tfinger.dx * static_cast<float>(m_width),
                                              event.tfinger.dy * static_cast<float>(m_height)};
                }
            }
            else
            {
                auto it = std::find_if(m_input.touches.begin(), m_input.touches.end(),
                                       [fingerId](const TouchPoint& touch) { return touch.id == fingerId; });
                if(it != m_input.touches.end())
                    m_input.touches.erase(it);
            }
            continue;
        }

        if(event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        {
            if(!IsOurWindow(event.button.windowID) || event.button.button != SDL_BUTTON_RIGHT)
                continue;
            const bool down           = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            m_input.rightMouseDown    = down;
            m_input.rightMousePressed = down;
            if(!down && m_input.relativeMouseEnabled)
                SetRelativeMouseMode(false);
            continue;
        }

        if(event.type == SDL_EVENT_MOUSE_MOTION)
        {
            if(m_input.relativeMouseEnabled && IsOurWindow(event.motion.windowID))
            {
                m_input.mouseDeltaX += event.motion.xrel;
                m_input.mouseDeltaY += event.motion.yrel;
            }
            continue;
        }

        if(event.type == SDL_EVENT_MOUSE_WHEEL)
        {
            if(m_input.relativeMouseEnabled && IsOurWindow(event.wheel.windowID))
            {
                const float direction = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.F : 1.F;
                m_input.wheelDeltaY += event.wheel.y * direction;
            }
            continue;
        }
    }

    return true;
}

bool WSIPlatformSDL3::SetRelativeMouseMode(bool enabled)
{
    if(m_window == nullptr)
        return !enabled;

    if(enabled == m_input.relativeMouseEnabled)
        return true;

    const bool result = SDL_SetWindowRelativeMouseMode(m_window, enabled);
    if(!result)
        SPARK_LOG_ERROR("Failed to {} relative mouse mode.", enabled ? "enable" : "disable");

    m_input.relativeMouseEnabled = result ? enabled : false;
    ClearMouseDeltas();
    m_input.rightMousePressed = false;
    return result;
}

bool WSIPlatformSDL3::ConsumeResizeRequest()
{
    const bool requested = m_resizeRequested;
    m_resizeRequested    = false;
    return requested;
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
