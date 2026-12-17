#pragma once

#include <cstdint>
#include <optional>

#include "camera/camera_controller.h"
#include "event/input_state.h"
#include "event/virtual_joystick.h"

namespace spark::camera {

// Maps already-filtered InputState to a platform-agnostic CameraControlInput.
// Owns the virtual joystick and the two touch ids (left stick / right look).
// Uses active state queries only; never subscribes to InputStateEvent, so the
// intent is applied exactly once per frame.
class FlyCameraInput
{
public:
    [[nodiscard]] CameraControlInput            Update(const event::InputState& state);
    [[nodiscard]] bool                          WantsRelativeMouseMode() const { return m_wantsRelativeMouseMode; }
    [[nodiscard]] const event::VirtualJoystick& GetVirtualJoystick() const { return m_joystick; }

    // True once a touch has been observed; the sample decides whether to draw the hint.
    [[nodiscard]] bool UsesTouch() const;
    void               SetUsesTouch(bool usesTouch);

private:
    void UpdateTouches(const event::InputState& state, CameraControlInput& input);

    event::VirtualJoystick  m_joystick;
    std::optional<uint64_t> m_stickFinger;
    std::optional<uint64_t> m_lookFinger;
    bool                    m_wantsRelativeMouseMode = false;
    bool                    m_usesTouch              = false;

    static constexpr float MouseRadiansPerPoint = 0.003F;
    static constexpr float TouchRadiansPerPoint = 0.0043633231F;  // 0.25 degrees
};

}  // namespace spark::camera
