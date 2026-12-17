#include "fly_camera_input.h"

#include <algorithm>

#include "event/input_types.h"

namespace spark::sample {

using namespace spark::event;

FlyCameraInput::FlyCameraInput(SetRelativeMouse setRelativeMouse)
    : m_setRelativeMouse(std::move(setRelativeMouse))
{
}

camera::CameraControlInput FlyCameraInput::Update(const InputState& state, float /*deltaSeconds*/)
{
    camera::CameraControlInput input;

    const bool roaming = state.IsFocused() && state.IsMouseButtonDown(MouseButton::Right) && state.IsRelativeMouseEnabled();

    // Request lock on the press edge; grant of relative mode enables movement.
    if(state.IsFocused() && state.IsMouseButtonPressed(MouseButton::Right) && !state.IsRelativeMouseEnabled() && m_setRelativeMouse)
    {
        m_setRelativeMouse(true);
    }

    // Release, focus loss or cancel ends roaming and unlocks immediately.
    if(m_wasRoaming && !roaming && m_setRelativeMouse)
    {
        m_setRelativeMouse(false);
    }
    m_wasRoaming = roaming;

    if(roaming)
    {
        const auto axis = [&state](Key positive, Key negative) {
            return float(state.IsKeyDown(positive)) - float(state.IsKeyDown(negative));
        };
        // Q is down, E is up (matching the original mapping).
        input.move       = {axis(Key::D, Key::A), axis(Key::E, Key::Q), axis(Key::W, Key::S)};
        input.boost      = state.IsKeyDown(Key::LeftShift) || state.IsKeyDown(Key::RightShift);
        input.lookDelta  = state.GetMouseDelta() * MouseRadiansPerPoint;
        input.speedDelta = state.GetMouseWheelDelta().y;
    }

    UpdateTouches(state, input);
    return input;
}

void FlyCameraInput::UpdateTouches(const InputState& state, camera::CameraControlInput& input)
{
    const std::span<const TouchPoint> touches    = state.GetTouches();
    const glm::vec2                   windowSize = state.GetWindowSize();

    const auto find = [&touches](uint64_t id) -> const TouchPoint* {
        for(const TouchPoint& touch : touches)
        {
            if(touch.id == id)
                return &touch;
        }
        return nullptr;
    };

    // Drop fingers that ended; the joystick resets when no stick finger remains.
    if(m_stickFinger && !find(*m_stickFinger))
        m_stickFinger.reset();
    if(m_lookFinger && !find(*m_lookFinger))
        m_lookFinger.reset();

    if(!touches.empty())
        m_usesTouch = true;

    const TouchPoint* stick = nullptr;
    const TouchPoint* look  = nullptr;

    for(const TouchPoint& touch : touches)
    {
        if(touch.id == m_stickFinger || touch.id == m_lookFinger)
            continue;
        if(windowSize.x <= 0.F)
            break;
        const bool leftHalf = touch.position.x < 0.5F * windowSize.x;
        if(leftHalf && !m_stickFinger)
        {
            m_stickFinger = touch.id;
            m_usesTouch   = true;
        }
        else if(!leftHalf && !m_lookFinger)
        {
            m_lookFinger = touch.id;
            m_usesTouch  = true;
        }
    }

    if(m_stickFinger)
        stick = find(*m_stickFinger);
    if(m_lookFinger)
        look = find(*m_lookFinger);

    m_joystick.Update(stick, windowSize);
    const glm::vec2 stickValue = m_joystick.GetValue();
    // x strafes right, y (screen-up remapped) moves forward.
    input.move.x += stickValue.x;
    input.move.z += stickValue.y;

    if(look)
    {
        input.lookDelta += look->delta * TouchRadiansPerPoint;
    }
}

const JoystickState& FlyCameraInput::GetJoystickState() const
{
    return m_joystick.GetState();
}

bool FlyCameraInput::UsesTouch() const
{
    return m_usesTouch;
}

void FlyCameraInput::SetUsesTouch(bool usesTouch)
{
    m_usesTouch = usesTouch;
}

}  // namespace spark::sample
