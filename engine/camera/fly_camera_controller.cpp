#include "camera/fly_camera_controller.h"

#include "camera/camera.h"

#include <cassert>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

namespace spark::camera {
namespace {

bool IsFinite(float value)
{
    return std::isfinite(value);
}

bool IsFinite(const glm::vec2& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y);
}

bool IsFinite(const glm::vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool IsValid(const FlyCameraSettings& settings)
{
    return IsFinite(settings.moveSpeed) && settings.moveSpeed >= settings.minMoveSpeed && settings.moveSpeed <= settings.maxMoveSpeed
           && IsFinite(settings.boostMultiplier) && settings.boostMultiplier > 0.F && IsFinite(settings.mouseSensitivity)
           && settings.mouseSensitivity > 0.F && IsFinite(settings.minMoveSpeed) && settings.minMoveSpeed > 0.F
           && IsFinite(settings.maxMoveSpeed) && settings.maxMoveSpeed >= settings.minMoveSpeed
           && IsFinite(settings.wheelSpeedMultiplier) && settings.wheelSpeedMultiplier > 0.F;
}

glm::quat BuildOrientation(float yaw, float pitch)
{
    const glm::quat yawRotation   = glm::angleAxis(yaw, glm::vec3{0.F, 1.F, 0.F});
    const glm::quat pitchRotation = glm::angleAxis(pitch, glm::vec3{1.F, 0.F, 0.F});
    return glm::normalize(yawRotation * pitchRotation);
}

}  // namespace

FlyCameraController::FlyCameraController(const FlyCameraSettings& settings)
    : m_settings(settings)
    , m_moveSpeed(settings.moveSpeed)
{
    if(!IsValid(settings))
    {
        assert(false && "Invalid FlyCameraSettings; using defaults.");
        m_settings  = FlyCameraSettings{};
        m_moveSpeed = m_settings.moveSpeed;
    }
}

float FlyCameraController::GetMoveSpeed() const
{
    return m_moveSpeed;
}

void FlyCameraController::Update(Camera& camera, const CameraControlInput& input, float deltaSeconds)
{
    if(!input.active || !IsFinite(input.move) || !IsFinite(input.lookDelta) || !IsFinite(input.wheelDelta) || !IsFinite(deltaSeconds))
    {
        return;
    }

    glm::quat orientation = glm::normalize(camera.GetRotation());

    if(input.lookDelta.x != 0.F || input.lookDelta.y != 0.F)
    {
        const glm::vec3 forward = orientation * glm::vec3{0.F, 0.F, -1.F};
        const glm::vec3 right   = orientation * glm::vec3{1.F, 0.F, 0.F};

        // Derive yaw from the horizontal right axis: it stays well-defined even
        // when the view direction is nearly parallel to world +Y.
        float yaw   = std::atan2(-right.z, right.x);
        float pitch = std::asin(glm::clamp(forward.y, -1.F, 1.F));

        yaw -= input.lookDelta.x * m_settings.mouseSensitivity;
        pitch = glm::clamp(pitch - input.lookDelta.y * m_settings.mouseSensitivity, -glm::radians(89.F), glm::radians(89.F));
        orientation = BuildOrientation(yaw, pitch);
        camera.SetRotation(orientation);
    }

    m_moveSpeed       = glm::clamp(m_moveSpeed * std::pow(m_settings.wheelSpeedMultiplier, input.wheelDelta),
                                   m_settings.minMoveSpeed, m_settings.maxMoveSpeed);
    const float speed = m_moveSpeed * (input.boost ? m_settings.boostMultiplier : 1.F);

    if(deltaSeconds <= 0.F)
        return;

    glm::vec3   move       = input.move;
    const float moveLength = glm::length(move);
    if(moveLength > 1.F)
        move /= moveLength;

    const glm::vec3 forward   = orientation * glm::vec3{0.F, 0.F, -1.F};
    const glm::vec3 right     = orientation * glm::vec3{1.F, 0.F, 0.F};
    glm::vec3       direction = forward * move.z + right * move.x + glm::vec3{0.F, 1.F, 0.F} * move.y;

    const float directionLength = glm::length(direction);
    if(directionLength > 1.F)
        direction /= directionLength;

    camera.SetPosition(camera.GetPosition() + direction * (deltaSeconds * speed));
}

}  // namespace spark::camera
