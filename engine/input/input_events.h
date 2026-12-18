#pragma once

#include <cstdint>
#include <type_traits>

#include "math/math.h"
#include "event/event.h"
#include "input_types.h"
#include "input_state.h"

namespace spark::input {

struct KeyEvent final : event::IEvent
{
    KeyEvent(Key key, KeyAction action)
        : key(key)
        , action(action)
    {
    }

    Key       key;
    KeyAction action;
};

struct MouseMoveEvent final : event::IEvent
{
    MouseMoveEvent(math::vec2 position, math::vec2 delta)
        : position(position)
        , delta(delta)
    {
    }

    math::vec2 position;
    math::vec2 delta;
};

struct MouseButtonEvent final : event::IEvent
{
    MouseButtonEvent(MouseButton button, bool pressed, math::vec2 position)
        : button(button)
        , pressed(pressed)
        , position(position)
    {
    }

    MouseButton button;
    bool        pressed;
    math::vec2  position;
};

struct MouseWheelEvent final : event::IEvent
{
    explicit MouseWheelEvent(math::vec2 delta)
        : delta(delta)
    {
    }

    math::vec2 delta;
};

struct TouchDownEvent final : event::IEvent
{
    TouchDownEvent(uint64_t id, math::vec2 position)
        : id(id)
        , position(position)
    {
    }

    uint64_t   id;
    math::vec2 position;
};

struct TouchMoveEvent final : event::IEvent
{
    TouchMoveEvent(uint64_t id, math::vec2 position, math::vec2 delta)
        : id(id)
        , position(position)
        , delta(delta)
    {
    }

    uint64_t   id;
    math::vec2 position;
    math::vec2 delta;
};

struct TouchUpEvent final : event::IEvent
{
    TouchUpEvent(uint64_t id, math::vec2 position)
        : id(id)
        , position(position)
    {
    }

    uint64_t   id;
    math::vec2 position;
};

struct TouchCancelEvent final : event::IEvent
{
    explicit TouchCancelEvent(uint64_t id)
        : id(id)
    {
    }

    uint64_t id;
};

struct WindowFocusEvent final : event::IEvent
{
    explicit WindowFocusEvent(bool focused)
        : focused(focused)
    {
    }

    bool focused;
};

struct WindowResizeEvent final : event::IEvent
{
    WindowResizeEvent(uint32_t width, uint32_t height)
        : width(width)
        , height(height)
    {
    }

    uint32_t width;
    uint32_t height;
};

struct WindowCloseEvent final : event::IEvent
{
};

// Borrows the InputState owned by InputTracker; never enqueue this event.
struct InputStateEvent final : event::IEvent
{
    InputStateEvent(const InputState* state, float deltaSeconds)
        : state(state)
        , deltaSeconds(deltaSeconds)
    {
    }

    const InputState* state;
    float             deltaSeconds;
};

}  // namespace spark::input

namespace spark::event {
// InputStateEvent borrows state owned by InputTracker; it must not be enqueued.
template <>
struct Enqueueable<input::InputStateEvent> : std::false_type
{
};

}  // namespace spark::event
