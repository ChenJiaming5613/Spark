#include "virtual_joystick.h"

#include <algorithm>

namespace spark::input {

namespace {

constexpr float RadiusFraction = 0.15F;
constexpr float MinRadius      = 40.F;
constexpr float MaxRadius      = 120.F;
constexpr float DeadZone       = 0.08F;

}  // namespace

VirtualJoystick::VirtualJoystick() = default;

void VirtualJoystick::Reset()
{
    m_state = JoystickState{};
    m_value = math::vec2{0.F};
}

void VirtualJoystick::Update(const TouchPoint* touch, math::vec2 windowSize)
{
    const float radius = math::clamp(RadiusFraction * std::min(windowSize.x, windowSize.y), MinRadius, MaxRadius);
    m_state.radius     = radius;

    if(!touch)
    {
        m_state.active = false;
        m_state.center = {2.F * radius, windowSize.y - 2.F * radius};
        m_state.knob   = m_state.center;
        m_value        = math::vec2{0.F};
        return;
    }

    const bool starting = !m_state.active || m_touchId != touch->id || touch->pressed;
    m_state.active      = true;
    if(starting)
    {
        m_state.center = touch->startPosition;
        m_touchId      = touch->id;
    }

    // Dragging past the rim pulls the stick along, so reversing responds immediately.
    math::vec2  offset   = touch->position - m_state.center;
    const float distance = math::length(offset);
    if(distance > radius)
    {
        m_state.center = touch->position - offset * (radius / distance);
        offset *= radius / distance;
    }
    m_state.knob = m_state.center + offset;

    math::vec2  deflection = offset / radius;
    const float amount     = math::length(deflection);
    if(amount < DeadZone)
    {
        m_value = math::vec2{0.F};
        return;
    }
    deflection *= (amount - DeadZone) / ((1.F - DeadZone) * amount);
    m_value = {deflection.x, -deflection.y};  // screen y grows downward
}

math::vec2 VirtualJoystick::GetValue() const
{
    return m_value;
}

const JoystickState& VirtualJoystick::GetState() const
{
    return m_state;
}

}  // namespace spark::input
