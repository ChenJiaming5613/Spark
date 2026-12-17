#pragma once

#include "camera/camera_controller.h"

#include <glm/gtc/quaternion.hpp>

namespace spark::camera {

struct FlyCameraSettings
{
    float moveSpeed              = 5.F;
    float boostMultiplier        = 4.F;
    float mouseSensitivity       = 0.003F;  // radians per window point
    float minMoveSpeed           = 0.01F;
    float maxMoveSpeed           = 100.F;
    float wheelSpeedMultiplier   = 1.25F;
    float touchSensitivity       = 0.0043633231F;  // 0.25 degrees per window point, as in MEngine
    float joystickRadiusFraction = 0.15F;          // of the shorter viewport side
    float minJoystickRadius      = 40.F;           // window points
    float maxJoystickRadius      = 120.F;          // window points
    float joystickDeadZone       = 0.08F;          // fraction of the radius
};

// Visual state of the virtual joystick, consumed by the ImGui overlay in the sample.
struct JoystickState
{
    bool      active = false;
    glm::vec2 center = {0.F, 0.F};
    glm::vec2 knob   = {0.F, 0.F};
    float     radius = 0.F;
};

class FlyCameraController final : public CameraController
{
public:
    explicit FlyCameraController(const FlyCameraSettings& settings = {});

    void                Update(Camera& camera, const CameraControlInput& input, float deltaSeconds) override;
    [[nodiscard]] float GetMoveSpeed() const;
    void                SetMoveSpeed(float speed);

    // Home pose used by ResetView. The sample supplies the initial composed view.
    void SetHomeView(const glm::vec3& position, const glm::quat& rotation);
    void ResetView(Camera& camera);

    // Touch devices show the idle joystick hint from startup; desktop devices once touch is observed.
    void                               SetUsesTouch(bool usesTouch);
    [[nodiscard]] bool                 UsesTouch() const;
    [[nodiscard]] const JoystickState& GetJoystickState() const;

private:
    void      ApplyLook(Camera& camera, glm::vec2 delta, float sensitivity);
    glm::vec2 UpdateTouches(Camera& camera, const CameraControlInput& input);

    FlyCameraSettings m_settings;
    float             m_moveSpeed;
    glm::vec3         m_homePosition = {0.F, 0.F, 0.F};
    glm::quat         m_homeRotation = {1.F, 0.F, 0.F, 0.F};
    JoystickState     m_joystick;
    bool              m_joystickWasActive = false;
    bool              m_usesTouch         = false;
};

}  // namespace spark::camera
