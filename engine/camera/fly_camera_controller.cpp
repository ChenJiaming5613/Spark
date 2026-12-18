#include "camera/fly_camera_controller.h"

#include <cassert>
#include <cmath>
#include "camera/camera.h"
#include "math/math.h"
#include "base/log.h"

namespace spark::camera {
namespace {

bool IsValid(const FlyCameraControllerSettings& settings)
{
    return math::IsFinite(settings.moveSpeed) && settings.moveSpeed >= settings.minMoveSpeed
           && settings.moveSpeed <= settings.maxMoveSpeed && math::IsFinite(settings.boostMultiplier)
           && settings.boostMultiplier > 0.F && math::IsFinite(settings.minMoveSpeed) && settings.minMoveSpeed > 0.F
           && math::IsFinite(settings.maxMoveSpeed) && settings.maxMoveSpeed >= settings.minMoveSpeed
           && math::IsFinite(settings.wheelSpeedMultiplier) && settings.wheelSpeedMultiplier > 0.F;
}

math::quat BuildOrientation(float yaw, float pitch)
{
    const math::quat yawRotation   = math::angleAxis(yaw, math::vec3{0.F, 1.F, 0.F});
    const math::quat pitchRotation = math::angleAxis(pitch, math::vec3{1.F, 0.F, 0.F});
    return math::normalize(yawRotation * pitchRotation);
}

}  // namespace

FlyCameraController::FlyCameraController(const FlyCameraControllerSettings& settings)
    : m_settings(settings)
    , m_moveSpeed(settings.moveSpeed)
{
    if(!IsValid(settings))
    {
        SPARK_LOG_ERROR("Invalid FlyCameraSettings; using defaults.");
        m_settings  = FlyCameraControllerSettings{};
        m_moveSpeed = m_settings.moveSpeed;
    }
}

float FlyCameraController::GetMoveSpeed() const
{
    return m_moveSpeed;
}

void FlyCameraController::SetMoveSpeed(float speed)
{
    if(math::IsFinite(speed) && speed >= m_settings.minMoveSpeed && speed <= m_settings.maxMoveSpeed)
    {
        m_moveSpeed = speed;
    }
}

void FlyCameraController::SetHomeView(const math::vec3& position, const math::quat& rotation)
{
    if(math::IsFinite(position) && math::IsFinite(rotation) && math::dot(rotation, rotation) > 0.F)
    {
        m_homePosition = position;
        m_homeRotation = math::normalize(rotation);
    }
}

void FlyCameraController::ResetView(Camera& camera) const
{
    camera.SetPosition(m_homePosition);
    camera.SetRotation(m_homeRotation);
}

void FlyCameraController::ApplyLook(Camera& camera, math::vec2 delta)
{
    // delta is already in radians; +X yaws right, +Y pitches down.
    const math::quat orientation = math::normalize(camera.GetRotation());
    const math::vec3 forward     = orientation * math::vec3{0.F, 0.F, -1.F};
    const math::vec3 right       = orientation * math::vec3{1.F, 0.F, 0.F};

    float yaw   = std::atan2(-right.z, right.x);
    float pitch = std::asin(math::clamp(forward.y, -1.F, 1.F));

    yaw -= delta.x;
    pitch = math::clamp(pitch - delta.y, -math::radians(89.F), math::radians(89.F));
    camera.SetRotation(BuildOrientation(yaw, pitch));
}

void FlyCameraController::Update(Camera& camera, const CameraControlInput& input, float deltaSeconds)
{
    if(!math::IsFinite(input.move) || !math::IsFinite(input.lookDelta) || !math::IsFinite(input.speedDelta)
       || !math::IsFinite(deltaSeconds))
    {
        return;
    }

    if(input.lookDelta.x != 0.F || input.lookDelta.y != 0.F)
    {
        ApplyLook(camera, input.lookDelta);
    }

    m_moveSpeed       = math::clamp(m_moveSpeed * std::pow(m_settings.wheelSpeedMultiplier, input.speedDelta),
                                    m_settings.minMoveSpeed, m_settings.maxMoveSpeed);
    const float speed = m_moveSpeed * (input.boost ? m_settings.boostMultiplier : 1.F);

    if(deltaSeconds <= 0.F)
    {
        return;
    }

    math::vec3  move       = input.move;
    const float moveLength = math::length(move);
    if(moveLength > 1.F)
    {
        move /= moveLength;
    }

    const math::quat orientation = math::normalize(camera.GetRotation());
    const math::vec3 forward     = orientation * math::vec3{0.F, 0.F, -1.F};
    const math::vec3 right       = orientation * math::vec3{1.F, 0.F, 0.F};
    math::vec3       direction   = forward * move.z + right * move.x + math::vec3{0.F, 1.F, 0.F} * move.y;

    const float directionLength = math::length(direction);
    if(directionLength > 1.F)
    {
        direction /= directionLength;
    }

    camera.SetPosition(camera.GetPosition() + direction * (deltaSeconds * speed));
}

}  // namespace spark::camera
