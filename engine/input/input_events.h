#pragma once

#include <cstdint>
#include <type_traits>

#include "math/math.h"

#include "event/event.h"
#include "input_types.h"
#include "input_state.h"

namespace spark::input {

struct KeyEvent final : public event::IEvent
{
    KeyEvent(Key key, KeyAction action)
        : key(key)
        , action(action)
    {
    }

    Key       key;
    KeyAction action;
};

struct MouseMoveEvent final : public event::IEvent
{
    MouseMoveEvent(math::vec2 position, math::vec2 delta)
        : position(position)
        , delta(delta)
    {
    }

    math::vec2 position;
    math::vec2 delta;
};

struct MouseButtonEvent final : public event::IEvent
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

struct MouseWheelEvent final : public event::IEvent
{
    MouseWheelEvent(math::vec2 delta)
        : delta(delta)
    {
    }

    math::vec2 delta;
};

struct TouchDownEvent final : public event::IEvent
{
    TouchDownEvent(uint64_t id, math::vec2 position)
        : id(id)
        , position(position)
    {
    }

    uint64_t   id;
    math::vec2 position;
};

struct TouchMoveEvent final : public event::IEvent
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

struct TouchUpEvent final : public event::IEvent
{
    TouchUpEvent(uint64_t id, math::vec2 position)
        : id(id)
        , position(position)
    {
    }

    uint64_t   id;
    math::vec2 position;
};

struct TouchCancelEvent final : public event::IEvent
{
    TouchCancelEvent(uint64_t id)
        : id(id)
    {
    }

    uint64_t id;
};

struct WindowFocusEvent final : public event::IEvent
{
    WindowFocusEvent(bool focused)
        : focused(focused)
    {
    }

    bool focused;
};

struct WindowResizeEvent final : public event::IEvent
{
    WindowResizeEvent(uint32_t width, uint32_t height)
        : width(width)
        , height(height)
    {
    }

    uint32_t width;
    uint32_t height;
};

struct WindowCloseEvent final : public event::IEvent
{
};

// Borrows the InputState owned by InputTracker; never enqueue this event.
struct InputStateEvent final : public event::IEvent
{
    InputStateEvent(const InputState& state, float deltaSeconds)
        : state(state)
        , deltaSeconds(deltaSeconds)
    {
    }

    const InputState& state;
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
