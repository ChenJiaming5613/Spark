#pragma once

#include "math/math.h"

#include "input_types.h"

namespace spark::input {

struct JoystickState
{
    bool       active = false;
    math::vec2 center{0.F};
    math::vec2 knob{0.F};
    float      radius = 0.F;
};

// Left-half virtual joystick. Consumes one application-owned touch and maps it
// to a normalized movement vector. Math migrated from FlyCameraController.
class VirtualJoystick
{
public:
    VirtualJoystick();

    // Rebuilds the value for this frame. touch == nullptr means idle:
    // clears active state, resets the center and zeroes the value.
    void Update(const TouchPoint* touch, math::vec2 windowSize);
    // Overload scoped to a sub-viewport rectangle (e.g. docked Scene viewport).
    void Update(const TouchPoint* touch, math::vec2 viewportOrigin, math::vec2 viewportSize);

    void Reset();

    [[nodiscard]] math::vec2           GetValue() const;
    [[nodiscard]] const JoystickState& GetState() const;

private:
    JoystickState m_state;
    math::vec2    m_value{0.F};
    uint64_t      m_touchId = 0;
};

}  // namespace spark::input
