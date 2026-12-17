#pragma once

#include <glm/glm.hpp>

#include "camera/camera.h"

namespace spark::camera {

struct PerspectiveDesc
{
    float verticalFovRadians = glm::radians(60.F);
    float nearPlane          = 0.1F;
    float farPlane           = 1000.F;
};

class PerspectiveCamera final : public Camera
{
public:
    explicit PerspectiveCamera(const PerspectiveDesc& desc = {});

    void                    SetPerspective(const PerspectiveDesc& desc);
    [[nodiscard]] glm::mat4 GetProjectionMatrix(float aspectRatio) const override;

private:
    PerspectiveDesc m_perspective{};
};

}  // namespace spark::camera
