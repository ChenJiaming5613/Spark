#pragma once

#include <cstdint>
#include <type_traits>

#include <glm/glm.hpp>

#include "event_manager.h"
#include "input_types.h"
#include "input_state.h"

namespace spark::event {

struct KeyEvent
{
    Key       key;
    KeyAction action;
};

struct MouseMoveEvent
{
    glm::vec2 position;
    glm::vec2 delta;
};

struct MouseButtonEvent
{
    MouseButton button;
    bool        pressed;
    glm::vec2   position;
};

struct MouseWheelEvent
{
    glm::vec2 delta;
};

struct TouchDownEvent
{
    uint64_t  id;
    glm::vec2 position;
};

struct TouchMoveEvent
{
    uint64_t  id;
    glm::vec2 position;
    glm::vec2 delta;
};

struct TouchUpEvent
{
    uint64_t  id;
    glm::vec2 position;
};

struct TouchCancelEvent
{
    uint64_t id;
};

struct WindowFocusEvent
{
    bool focused;
};

struct WindowResizeEvent
{
    uint32_t width;
    uint32_t height;
};

struct WindowCloseEvent
{
};

// Borrows the InputState owned by InputTracker; never enqueue this event.
struct InputStateEvent
{
    const InputState& state;
    float             deltaSeconds;
};

// InputStateEvent borrows state owned by InputTracker; it must not be enqueued.
template <>
struct Enqueueable<InputStateEvent> : std::false_type
{
};

}  // namespace spark::event
