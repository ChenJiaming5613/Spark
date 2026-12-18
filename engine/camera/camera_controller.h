#pragma once

#include "math/math.h"

namespace spark::camera {

class Camera;

struct CameraControlInput
{
    math::vec3 move{0.F};       // +X right, +Y world up, +Z forward along view; length in [0, 1]
    math::vec2 lookDelta{0.F};  // radians this frame: +X right, +Y down; applied once, not scaled by dt
    float      speedDelta = 0.F;
    bool       boost      = false;
};

class CameraController
{
public:
    virtual ~CameraController()                                                              = default;
    virtual void Update(Camera& camera, const CameraControlInput& input, float deltaSeconds) = 0;
};

}  // namespace spark::camera
