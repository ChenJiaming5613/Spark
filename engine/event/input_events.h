#pragma once

#include <cstdint>
#include <type_traits>

#include "math/math.h"

#include "event.h"
#include "input_types.h"
#include "input_state.h"

namespace spark::event {

struct KeyEvent final : public IEvent
{
    KeyEvent(Key key, KeyAction action)
        : key(key)
        , action(action)
    {
    }

    Key       key;
    KeyAction action;
};

struct MouseMoveEvent final : public IEvent
{
    MouseMoveEvent(math::vec2 position, math::vec2 delta)
        : position(position)
        , delta(delta)
    {
    }

    math::vec2 position;
    math::vec2 delta;
};

struct MouseButtonEvent final : public IEvent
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

struct MouseWheelEvent final : public IEvent
{
    MouseWheelEvent(math::vec2 delta)
        : delta(delta)
    {
    }

    math::vec2 delta;
};

struct TouchDownEvent final : public IEvent
{
    TouchDownEvent(uint64_t id, math::vec2 position)
        : id(id)
        , position(position)
    {
    }

    uint64_t   id;
    math::vec2 position;
};

struct TouchMoveEvent final : public IEvent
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

struct TouchUpEvent final : public IEvent
{
    TouchUpEvent(uint64_t id, math::vec2 position)
        : id(id)
        , position(position)
    {
    }

    uint64_t   id;
    math::vec2 position;
};

struct TouchCancelEvent final : public IEvent
{
    TouchCancelEvent(uint64_t id)
        : id(id)
    {
    }

    uint64_t id;
};

struct WindowFocusEvent final : public IEvent
{
    WindowFocusEvent(bool focused)
        : focused(focused)
    {
    }

    bool focused;
};

struct WindowResizeEvent final : public IEvent
{
    WindowResizeEvent(uint32_t width, uint32_t height)
        : width(width)
        , height(height)
    {
    }

    uint32_t width;
    uint32_t height;
};

struct WindowCloseEvent final : public IEvent
{
};

// Borrows the InputState owned by InputTracker; never enqueue this event.
struct InputStateEvent final : public IEvent
{
    InputStateEvent(const InputState& state, float deltaSeconds)
        : state(state)
        , deltaSeconds(deltaSeconds)
    {
    }

    const InputState& state;
    float             deltaSeconds;
};

// InputStateEvent borrows state owned by InputTracker; it must not be enqueued.
template <>
struct Enqueueable<InputStateEvent> : std::false_type
{
};

}  // namespace spark::event
