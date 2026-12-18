#pragma once

#include "camera/camera_controller.h"
#include "math/math.h"

namespace spark::camera {

struct FlyCameraControllerSettings
{
    float moveSpeed            = 5.F;
    float boostMultiplier      = 4.F;
    float minMoveSpeed         = 0.01F;
    float maxMoveSpeed         = 100.F;
    float wheelSpeedMultiplier = 1.25F;
};

class FlyCameraController final : public CameraController
{
public:
    explicit FlyCameraController(const FlyCameraControllerSettings& settings = {});

    void                Update(Camera& camera, const CameraControlInput& input, float deltaSeconds) override;
    [[nodiscard]] float GetMoveSpeed() const;
    void                SetMoveSpeed(float speed);

    void SetHomeView(const math::vec3& position, const math::quat& rotation);
    void ResetView(Camera& camera) const;

private:
    static void ApplyLook(Camera& camera, math::vec2 delta);

    FlyCameraControllerSettings m_settings;
    float                       m_moveSpeed;
    math::vec3                  m_homePosition = {0.F, 0.F, 0.F};
    math::quat                  m_homeRotation = {1.F, 0.F, 0.F, 0.F};
};

}  // namespace spark::camera
