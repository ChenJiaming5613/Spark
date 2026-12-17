#pragma once

#include "camera/camera_controller.h"

#include <glm/gtc/quaternion.hpp>

namespace spark::camera {

struct FlyCameraSettings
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
    explicit FlyCameraController(const FlyCameraSettings& settings = {});

    void                Update(Camera& camera, const CameraControlInput& input, float deltaSeconds) override;
    [[nodiscard]] float GetMoveSpeed() const;
    void                SetMoveSpeed(float speed);

    // Home pose used by ResetView. The sample supplies the initial composed view.
    void SetHomeView(const glm::vec3& position, const glm::quat& rotation);
    void ResetView(Camera& camera);

private:
    void ApplyLook(Camera& camera, glm::vec2 delta);

    FlyCameraSettings m_settings;
    float             m_moveSpeed;
    glm::vec3         m_homePosition = {0.F, 0.F, 0.F};
    glm::quat         m_homeRotation = {1.F, 0.F, 0.F, 0.F};
};

}  // namespace spark::camera
