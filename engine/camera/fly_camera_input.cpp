#include "fly_camera_input.h"

#include "event/input_types.h"

namespace spark::camera {

using namespace spark::event;

CameraControlInput FlyCameraInput::Update(const InputState& state)
{
    CameraControlInput input;
    const bool         held    = state.IsFocused() && state.IsMouseButtonDown(MouseButton::Right);
    const bool         roaming = held && state.IsRelativeMouseEnabled();
    // A failed lock request is retried only on a fresh press.
    m_wantsRelativeMouseMode = roaming || (held && state.IsMouseButtonPressed(MouseButton::Right));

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

void FlyCameraInput::UpdateTouches(const InputState& state, CameraControlInput& input)
{
    const std::span<const TouchPoint> touches    = state.GetTouches();
    const math::vec2                  windowSize = state.GetWindowSize();

    const auto find = [&touches](uint64_t id) -> const TouchPoint* {
        for(const TouchPoint& touch : touches)
        {
            if(touch.id == id)
                return &touch;
        }
        return nullptr;
    };

    // SDL can reuse an id between up and down within a single frame.
    auto retained = [&](std::optional<uint64_t>& id) -> const TouchPoint* {
        const TouchPoint* touch = id ? find(*id) : nullptr;
        if(touch && !touch->pressed)
            return touch;
        id.reset();
        return nullptr;
    };
    const TouchPoint* stick = retained(m_stickFinger);
    const TouchPoint* look  = retained(m_lookFinger);
    m_usesTouch |= !touches.empty();

    for(const TouchPoint& touch : touches)
    {
        if(touch.id == m_stickFinger || touch.id == m_lookFinger)
            continue;
        if(windowSize.x <= 0.F)
            break;
        const bool leftHalf = touch.startPosition.x < 0.5F * windowSize.x;
        if(leftHalf && !m_stickFinger)
        {
            m_stickFinger = touch.id;
            stick         = &touch;
        }
        else if(!leftHalf && !m_lookFinger)
        {
            m_lookFinger = touch.id;
            look         = &touch;
        }
    }

    m_joystick.Update(stick, windowSize);
    const math::vec2 stickValue = m_joystick.GetValue();
    // x strafes right, y (screen-up remapped) moves forward.
    input.move.x += stickValue.x;
    input.move.z += stickValue.y;

    if(look)
    {
        input.lookDelta += look->delta * TouchRadiansPerPoint;
    }
}

bool FlyCameraInput::UsesTouch() const
{
    return m_usesTouch;
}

void FlyCameraInput::SetUsesTouch(bool usesTouch)
{
    m_usesTouch = usesTouch;
}

}  // namespace spark::camera
