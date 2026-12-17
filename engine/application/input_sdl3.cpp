#include "input_sdl3.h"

#include "event/input_events.h"
#include "event/input_tracker.h"

#include <SDL3/SDL.h>

namespace spark::application {
namespace {

using namespace spark::event;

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
        case SDL_SCANCODE_F1:
            return Key::F1;
        case SDL_SCANCODE_SPACE:
            return Key::Space;
        case SDL_SCANCODE_ESCAPE:
            return Key::Escape;
        case SDL_SCANCODE_RETURN:
            return Key::Enter;
        default:
            return Key::Count;
    }
}

MouseButton MapMouseButton(uint8_t button)
{
    switch(button)
    {
        case SDL_BUTTON_LEFT:
            return MouseButton::Left;
        case SDL_BUTTON_RIGHT:
            return MouseButton::Right;
        case SDL_BUTTON_MIDDLE:
            return MouseButton::Middle;
        default:
            return MouseButton::Count;
    }
}

}  // namespace

bool TranslateSdlEvent(const SDL_Event& event, event::InputTracker& tracker, uint32_t width, uint32_t height, uint32_t ourWindowId)
{
    using namespace spark::event;

    const bool ours = ourWindowId != 0;

    switch(event.type)
    {
        case SDL_EVENT_QUIT:
            tracker.Process(WindowCloseEvent{});
            return false;

        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            if(!ours || event.window.windowID == ourWindowId)
            {
                tracker.Process(WindowCloseEvent{});
                return false;
            }
            return true;

        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            if(!ours || event.window.windowID == ourWindowId)
                tracker.Process(WindowFocusEvent{true});
            return true;

        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if(!ours || event.window.windowID == ourWindowId)
                tracker.Process(WindowFocusEvent{false});
            return true;

        case SDL_EVENT_WINDOW_RESIZED:
            if(!ours || event.window.windowID == ourWindowId)
            {
                tracker.Process(WindowResizeEvent{static_cast<uint32_t>(event.window.data1),
                                                  static_cast<uint32_t>(event.window.data2)});
            }
            return true;

        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            if(ours && event.key.windowID != ourWindowId)
                return true;
            const Key key = MapScancode(event.key.scancode);
            if(key == Key::Count)
                return true;
            KeyAction action = event.type == SDL_EVENT_KEY_DOWN ? KeyAction::Pressed : KeyAction::Released;
            if(event.type == SDL_EVENT_KEY_DOWN && event.key.repeat)
                action = KeyAction::Repeated;
            tracker.Process(KeyEvent{key, action});
            return true;
        }

        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED: {
            if(ours && event.tfinger.windowID != ourWindowId)
                return true;
            const uint64_t id = static_cast<uint64_t>(event.tfinger.fingerID);
            const math::vec2 position{event.tfinger.x * static_cast<float>(width), event.tfinger.y * static_cast<float>(height)};
            switch(event.type)
            {
                case SDL_EVENT_FINGER_DOWN:
                    tracker.Process(TouchDownEvent{id, position});
                    break;
                case SDL_EVENT_FINGER_MOTION:
                    tracker.Process(TouchMoveEvent{id, position,
                                                   math::vec2{event.tfinger.dx * static_cast<float>(width),
                                                              event.tfinger.dy * static_cast<float>(height)}});
                    break;
                case SDL_EVENT_FINGER_UP:
                    tracker.Process(TouchUpEvent{id, position});
                    break;
                case SDL_EVENT_FINGER_CANCELED:
                    tracker.Process(TouchCancelEvent{id});
                    break;
                default:
                    break;
            }
            return true;
        }

        // ImGui receives synthesized mouse events via the native callback.
        // The application already sees the corresponding 64-bit touch.
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if(event.button.which == SDL_TOUCH_MOUSEID || (ours && event.button.windowID != ourWindowId))
                return true;
            const MouseButton button = MapMouseButton(event.button.button);
            if(button == MouseButton::Count)
                return true;
            tracker.Process(MouseButtonEvent{button, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN,
                                             math::vec2{event.button.x, event.button.y}});
            return true;
        }

        case SDL_EVENT_MOUSE_MOTION:
            if(event.motion.which == SDL_TOUCH_MOUSEID || (ours && event.motion.windowID != ourWindowId))
                return true;
            tracker.Process(MouseMoveEvent{math::vec2{event.motion.x, event.motion.y},
                                           math::vec2{event.motion.xrel, event.motion.yrel}});
            return true;

        case SDL_EVENT_MOUSE_WHEEL: {
            if(event.wheel.which == SDL_TOUCH_MOUSEID || (ours && event.wheel.windowID != ourWindowId))
                return true;
            const float direction = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.F : 1.F;
            tracker.Process(MouseWheelEvent{math::vec2{event.wheel.x * direction, event.wheel.y * direction}});
            return true;
        }

        default:
            return true;
    }
}

}  // namespace spark::application
