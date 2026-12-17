#pragma once

#include <glm/glm.hpp>

namespace spark::camera {

class Camera;

// Left-half virtual joystick state, in window points with the origin at the top-left.
struct TouchJoystickInput
{
    bool      active       = false;
    glm::vec2 downPosition = {0.F, 0.F};  // where the finger landed
    glm::vec2 position     = {0.F, 0.F};  // current finger position
};

struct CameraControlInput
{
    glm::vec3 move{0.F};       // +X right, +Y world up, +Z forward along view
    glm::vec2 lookDelta{0.F};  // relative mouse delta, right and down are positive
    float     wheelDelta = 0.F;
    bool      active     = false;
    bool      boost      = false;

    // Touch input follows the same semantics as MEngine's fly camera. The camera module
    // stays platform-agnostic: values are already translated into window points.
    glm::vec2          viewportSize{0.F};
    TouchJoystickInput joystick{};
    glm::vec2          touchLookDelta{0.F};  // right-half finger delta, right and down are positive
    bool               uiWantsKeyboard = false;
};

class CameraController
{
public:
    virtual ~CameraController()                                                              = default;
    virtual void Update(Camera& camera, const CameraControlInput& input, float deltaSeconds) = 0;
};

}  // namespace spark::camera
