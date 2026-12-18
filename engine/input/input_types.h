#pragma once

#include <cstddef>
#include <cstdint>

#include "math/math.h"

namespace spark::input {

enum class Key : uint8_t
{
    W,
    A,
    S,
    D,
    Q,
    E,
    LeftShift,
    RightShift,
    F1,
    Space,
    Escape,
    Enter,
    Count,
};

inline constexpr size_t KeyCount = static_cast<size_t>(Key::Count);

enum class KeyAction : uint8_t
{
    Pressed,
    Released,
    Repeated,
};

enum class MouseButton : uint8_t
{
    Left,
    Right,
    Middle,
    Count,
};

inline constexpr size_t MouseButtonCount = static_cast<size_t>(MouseButton::Count);

// A touch visible to the business layer. Coordinates are window logical
// coordinates (top-left origin, right/down positive); id is never truncated.
struct TouchPoint
{
    uint64_t   id = 0;
    math::vec2 startPosition{0.F};
    math::vec2 position{0.F};
    math::vec2 delta{0.F};
    bool       pressed = false;
};

}  // namespace spark::input
