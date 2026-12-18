#pragma once

#include <cstdint>
#include <optional>

#include "camera/camera_controller.h"
#include "event/event_manager.h"
#include "input/input_state.h"
#include "input/virtual_joystick.h"

namespace spark::camera {

class FlyCameraControllerInput
{
public:
    explicit FlyCameraControllerInput(event::EventManager& manager);
    FlyCameraControllerInput(const FlyCameraControllerInput&)            = delete;
    FlyCameraControllerInput& operator=(const FlyCameraControllerInput&) = delete;
    FlyCameraControllerInput(FlyCameraControllerInput&&)                 = delete;
    FlyCameraControllerInput& operator=(FlyCameraControllerInput&&)      = delete;

    [[nodiscard]] const CameraControlInput&     GetControlInput() const { return m_control; }
    [[nodiscard]] bool                          WantsRelativeMouseMode() const { return m_wantsRelativeMouseMode; }
    [[nodiscard]] bool                          IsRelativeMouseEnabled() const { return m_relativeMouseEnabled; }
    [[nodiscard]] const input::VirtualJoystick& GetVirtualJoystick() const { return m_joystick; }

    [[nodiscard]] bool UsesTouch() const;
    void               SetUsesTouch(bool usesTouch);

private:
    void OnInputState(const input::InputState& state);
    void UpdateTouches(const input::InputState& state);

    input::VirtualJoystick   m_joystick;
    std::optional<uint64_t>  m_stickFinger;
    std::optional<uint64_t>  m_lookFinger;
    bool                     m_wantsRelativeMouseMode = false;
    bool                     m_usesTouch              = false;
    bool                     m_relativeMouseEnabled   = false;
    CameraControlInput       m_control{};
    event::EventSubscription m_subscription;

    static constexpr float MouseRadiansPerPoint = 0.003F;
    static constexpr float TouchRadiansPerPoint = 0.0043633231F;  // 0.25 degrees
};

}  // namespace spark::camera
