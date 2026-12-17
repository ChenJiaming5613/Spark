#pragma once

#include "camera/camera_controller.h"

namespace spark::camera {

struct FlyCameraSettings
{
    float moveSpeed            = 5.F;
    float boostMultiplier      = 4.F;
    float mouseSensitivity     = 0.003F;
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

private:
    FlyCameraSettings m_settings;
    float             m_moveSpeed;
};

}  // namespace spark::camera
