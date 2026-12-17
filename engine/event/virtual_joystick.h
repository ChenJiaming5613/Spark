#pragma once

#include <glm/glm.hpp>

#include "input_types.h"

namespace spark::event {

struct JoystickState
{
    bool      active = false;
    glm::vec2 center{0.F};
    glm::vec2 knob{0.F};
    float     radius = 0.F;
};

// Left-half virtual joystick. Consumes one application-owned touch and maps it
// to a normalized movement vector. Math migrated from FlyCameraController.
class VirtualJoystick
{
public:
    VirtualJoystick();

    // Rebuilds the value for this frame. touch == nullptr means idle:
    // clears active state, resets the center and zeroes the value.
    void Update(const TouchPoint* touch, glm::vec2 windowSize);

    void Reset();

    [[nodiscard]] glm::vec2            GetValue() const;
    [[nodiscard]] const JoystickState& GetState() const;

private:
    JoystickState m_state;
    glm::vec2     m_value{0.F};
    bool          m_wasActive = false;
};

}  // namespace spark::event
