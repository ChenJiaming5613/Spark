#pragma once

#include <cstdint>
#include <optional>

#include "camera/camera_controller.h"
#include "event/event_manager.h"
#include "input/input_state.h"
#include "input/virtual_joystick.h"

namespace spark::camera {

struct TouchRegion
{
    math::vec2 min{0.F};
    math::vec2 max{0.F};
};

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

    // Optional screen-space region used to position/scale the virtual joystick and split left/right touch halves.
    // std::nullopt uses the full window.
    void SetTouchRegion(std::optional<TouchRegion> region) { m_touchRegion = region; }

private:
    void OnInputState(const input::InputState& state);
    void UpdateTouches(const input::InputState& state);

    input::VirtualJoystick     m_joystick;
    std::optional<TouchRegion> m_touchRegion;
    std::optional<uint64_t>    m_stickFinger;
    std::optional<uint64_t>    m_lookFinger;
    bool                       m_wantsRelativeMouseMode = false;
    bool                       m_usesTouch              = false;
    bool                       m_relativeMouseEnabled   = false;
    CameraControlInput         m_control{};
    event::EventSubscription   m_subscription;

    static constexpr float MouseRadiansPerPoint = 0.003F;
    static constexpr float TouchRadiansPerPoint = 0.0043633231F;  // 0.25 degrees
};

}  // namespace spark::camera
