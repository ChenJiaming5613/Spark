#include "fly_camera_controller_input.h"
#include "input/input_events.h"

namespace spark::camera {

FlyCameraControllerInput::FlyCameraControllerInput(event::EventManager& manager)
    : m_subscription(manager.Subscribe<input::InputStateEvent>(
          [this](const input::InputStateEvent& frame) { OnInputState(*frame.state); }))
{
}

void FlyCameraControllerInput::OnInputState(const input::InputState& state)
{
    m_relativeMouseEnabled = state.IsRelativeMouseEnabled();
    m_control              = {};
    const bool held        = state.IsFocused() && state.IsMouseButtonDown(input::MouseButton::Right);
    const bool roaming     = held && m_relativeMouseEnabled;
    // A failed lock request is retried only on a fresh press.
    m_wantsRelativeMouseMode = roaming || (held && state.IsMouseButtonPressed(input::MouseButton::Right));

    if(roaming)
    {
        const auto axis = [&state](input::Key positive, input::Key negative) {
            return static_cast<float>(state.IsKeyDown(positive)) - static_cast<float>(state.IsKeyDown(negative));
        };
        // Q is down, E is up (matching the original mapping).
        m_control.move       = {axis(input::Key::D, input::Key::A), axis(input::Key::E, input::Key::Q),
                                axis(input::Key::W, input::Key::S)};
        m_control.boost      = state.IsKeyDown(input::Key::LeftShift) || state.IsKeyDown(input::Key::RightShift);
        m_control.lookDelta  = state.GetMouseDelta() * MouseRadiansPerPoint;
        m_control.speedDelta = state.GetMouseWheelDelta().y;
    }

    UpdateTouches(state);
}

void FlyCameraControllerInput::UpdateTouches(const input::InputState& state)
{
    const std::span<const input::TouchPoint> touches    = state.GetTouches();
    const math::vec2                         windowSize = state.GetWindowSize();

    const auto find = [&touches](uint64_t id) -> const input::TouchPoint* {
        for(const input::TouchPoint& touch : touches)
        {
            if(touch.id == id)
                return &touch;
        }
        return nullptr;
    };

    // SDL can reuse an id between up and down within a single frame.
    auto retained = [&](std::optional<uint64_t>& id) -> const input::TouchPoint* {
        const input::TouchPoint* touch = id ? find(*id) : nullptr;
        if(touch && !touch->pressed)
            return touch;
        id.reset();
        return nullptr;
    };
    const input::TouchPoint* stick = retained(m_stickFinger);
    const input::TouchPoint* look  = retained(m_lookFinger);
    m_usesTouch |= !touches.empty();

    const math::vec2 regionOrigin = m_touchRegion ? m_touchRegion->min : math::vec2{0.F};
    const math::vec2 regionSize   = m_touchRegion ? (m_touchRegion->max - m_touchRegion->min) : windowSize;
    const float      splitX       = regionOrigin.x + 0.5F * regionSize.x;

    for(const input::TouchPoint& touch : touches)
    {
        if(touch.id == m_stickFinger || touch.id == m_lookFinger)
            continue;
        if(regionSize.x <= 0.F || regionSize.y <= 0.F)
            break;
        const bool leftHalf = touch.startPosition.x < splitX;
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

    m_joystick.Update(stick, regionOrigin, regionSize);
    const math::vec2 stickValue = m_joystick.GetValue();
    // x strafes right, y (screen-up remapped) moves forward.
    m_control.move.x += stickValue.x;
    m_control.move.z += stickValue.y;

    if(look != nullptr)
    {
        m_control.lookDelta += look->delta * TouchRadiansPerPoint;
    }
}

bool FlyCameraControllerInput::UsesTouch() const
{
    return m_usesTouch;
}

void FlyCameraControllerInput::SetUsesTouch(bool usesTouch)
{
    m_usesTouch = usesTouch;
}

}  // namespace spark::camera
