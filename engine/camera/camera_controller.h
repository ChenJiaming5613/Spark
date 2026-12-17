#pragma once

#include <glm/glm.hpp>

namespace spark::camera {

class Camera;

struct CameraControlInput
{
    glm::vec3 move{0.F};       // +X right, +Y world up, +Z forward along view
    glm::vec2 lookDelta{0.F};  // relative mouse delta, right and down are positive
    float     wheelDelta = 0.F;
    bool      active     = false;
    bool      boost      = false;
};

class CameraController
{
public:
    virtual ~CameraController()                                                              = default;
    virtual void Update(Camera& camera, const CameraControlInput& input, float deltaSeconds) = 0;
};

}  // namespace spark::camera
