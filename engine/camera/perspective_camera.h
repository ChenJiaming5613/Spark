#pragma once

#include "math/math.h"
#include "camera/camera.h"

namespace spark::camera {

struct PerspectiveCameraDesc
{
    float fovY = math::radians(60.F);
    float near = 0.1F;
    float far  = 1000.F;
};

class PerspectiveCamera final : public Camera
{
public:
    explicit PerspectiveCamera(const PerspectiveCameraDesc& desc = {});

    void                                       SetPerspective(const PerspectiveCameraDesc& desc);
    [[nodiscard]] const PerspectiveCameraDesc& GetPerspective() const { return m_desc; }
    [[nodiscard]] math::mat4                   GetProjectionMatrix(float aspectRatio) const override;

private:
    PerspectiveCameraDesc m_desc{};
};

}  // namespace spark::camera
