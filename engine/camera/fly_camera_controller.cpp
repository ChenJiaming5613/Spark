#include "camera/fly_camera_controller.h"

#include "camera/camera.h"

#include <algorithm>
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

bool IsFinite(const glm::quat& value)
{
    return std::isfinite(value.w) && std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool IsValid(const FlyCameraSettings& settings)
{
    return IsFinite(settings.moveSpeed) && settings.moveSpeed >= settings.minMoveSpeed && settings.moveSpeed <= settings.maxMoveSpeed
           && IsFinite(settings.boostMultiplier) && settings.boostMultiplier > 0.F && IsFinite(settings.minMoveSpeed)
           && settings.minMoveSpeed > 0.F && IsFinite(settings.maxMoveSpeed) && settings.maxMoveSpeed >= settings.minMoveSpeed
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

void FlyCameraController::SetMoveSpeed(float speed)
{
    if(IsFinite(speed) && speed >= m_settings.minMoveSpeed && speed <= m_settings.maxMoveSpeed)
    {
        m_moveSpeed = speed;
    }
}

void FlyCameraController::SetHomeView(const glm::vec3& position, const glm::quat& rotation)
{
    if(IsFinite(position) && IsFinite(rotation) && glm::dot(rotation, rotation) > 0.F)
    {
        m_homePosition = position;
        m_homeRotation = glm::normalize(rotation);
    }
}

void FlyCameraController::ResetView(Camera& camera)
{
    camera.SetPosition(m_homePosition);
    camera.SetRotation(m_homeRotation);
}

void FlyCameraController::ApplyLook(Camera& camera, glm::vec2 delta)
{
    // delta is already in radians; +X yaws right, +Y pitches down.
    const glm::quat orientation = glm::normalize(camera.GetRotation());
    const glm::vec3 forward     = orientation * glm::vec3{0.F, 0.F, -1.F};
    const glm::vec3 right       = orientation * glm::vec3{1.F, 0.F, 0.F};

    float yaw   = std::atan2(-right.z, right.x);
    float pitch = std::asin(glm::clamp(forward.y, -1.F, 1.F));

    yaw -= delta.x;
    pitch = glm::clamp(pitch - delta.y, -glm::radians(89.F), glm::radians(89.F));
    camera.SetRotation(BuildOrientation(yaw, pitch));
}

void FlyCameraController::Update(Camera& camera, const CameraControlInput& input, float deltaSeconds)
{
    if(!IsFinite(input.move) || !IsFinite(input.lookDelta) || !IsFinite(input.speedDelta) || !IsFinite(deltaSeconds))
    {
        return;
    }

    if(input.lookDelta.x != 0.F || input.lookDelta.y != 0.F)
    {
        ApplyLook(camera, input.lookDelta);
    }

    m_moveSpeed       = glm::clamp(m_moveSpeed * std::pow(m_settings.wheelSpeedMultiplier, input.speedDelta),
                                   m_settings.minMoveSpeed, m_settings.maxMoveSpeed);
    const float speed = m_moveSpeed * (input.boost ? m_settings.boostMultiplier : 1.F);

    if(deltaSeconds <= 0.F)
    {
        return;
    }

    glm::vec3   move       = input.move;
    const float moveLength = glm::length(move);
    if(moveLength > 1.F)
    {
        move /= moveLength;
    }

    const glm::quat orientation = glm::normalize(camera.GetRotation());
    const glm::vec3 forward     = orientation * glm::vec3{0.F, 0.F, -1.F};
    const glm::vec3 right       = orientation * glm::vec3{1.F, 0.F, 0.F};
    glm::vec3       direction   = forward * move.z + right * move.x + glm::vec3{0.F, 1.F, 0.F} * move.y;

    const float directionLength = glm::length(direction);
    if(directionLength > 1.F)
    {
        direction /= directionLength;
    }

    camera.SetPosition(camera.GetPosition() + direction * (deltaSeconds * speed));
}

}  // namespace spark::camera
