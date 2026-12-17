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
    return IsFinite(settings.moveSpeed) && settings.moveSpeed >= settings.minMoveSpeed
           && settings.moveSpeed <= settings.maxMoveSpeed && IsFinite(settings.boostMultiplier)
           && settings.boostMultiplier > 0.F && IsFinite(settings.mouseSensitivity) && settings.mouseSensitivity > 0.F
           && IsFinite(settings.minMoveSpeed) && settings.minMoveSpeed > 0.F && IsFinite(settings.maxMoveSpeed)
           && settings.maxMoveSpeed >= settings.minMoveSpeed && IsFinite(settings.wheelSpeedMultiplier)
           && settings.wheelSpeedMultiplier > 0.F && IsFinite(settings.touchSensitivity) && settings.touchSensitivity > 0.F
           && IsFinite(settings.joystickRadiusFraction) && settings.joystickRadiusFraction > 0.F
           && IsFinite(settings.minJoystickRadius) && settings.minJoystickRadius > 0.F
           && IsFinite(settings.maxJoystickRadius) && settings.maxJoystickRadius >= settings.minJoystickRadius
           && IsFinite(settings.joystickDeadZone) && settings.joystickDeadZone >= 0.F && settings.joystickDeadZone < 1.F;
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
        m_moveSpeed = speed;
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
    m_joystickWasActive = false;
    m_joystick.active   = false;
}

void FlyCameraController::SetUsesTouch(bool usesTouch)
{
    m_usesTouch = usesTouch;
}

bool FlyCameraController::UsesTouch() const
{
    return m_usesTouch;
}

const JoystickState& FlyCameraController::GetJoystickState() const
{
    return m_joystick;
}

void FlyCameraController::ApplyLook(Camera& camera, glm::vec2 delta, float sensitivity)
{
    const glm::quat orientation = glm::normalize(camera.GetRotation());
    const glm::vec3 forward     = orientation * glm::vec3{0.F, 0.F, -1.F};
    const glm::vec3 right       = orientation * glm::vec3{1.F, 0.F, 0.F};

    // Derive yaw from the horizontal right axis: it stays well-defined even
    // when the view direction is nearly parallel to world +Y.
    float yaw   = std::atan2(-right.z, right.x);
    float pitch = std::asin(glm::clamp(forward.y, -1.F, 1.F));

    yaw -= delta.x * sensitivity;
    pitch = glm::clamp(pitch - delta.y * sensitivity, -glm::radians(89.F), glm::radians(89.F));
    camera.SetRotation(BuildOrientation(yaw, pitch));
}

// Returns the stick deflection: x strafes right, y moves forward, length in [0, 1].
glm::vec2 FlyCameraController::UpdateTouches(Camera& camera, const CameraControlInput& input)
{
    const float radius =
        glm::clamp(m_settings.joystickRadiusFraction * std::min(input.viewportSize.x, input.viewportSize.y),
                   m_settings.minJoystickRadius, m_settings.maxJoystickRadius);
    m_joystick.radius = radius;

    if(input.touchLookDelta.x != 0.F || input.touchLookDelta.y != 0.F)
        ApplyLook(camera, input.touchLookDelta, m_settings.touchSensitivity);

    if(!input.joystick.active)
    {
        m_joystick.active   = false;
        m_joystick.center   = {2.F * radius, input.viewportSize.y - 2.F * radius};
        m_joystick.knob     = m_joystick.center;
        m_joystickWasActive = false;
        return {0.F, 0.F};
    }

    m_joystick.active = true;
    if(!m_joystickWasActive)
    {
        m_joystick.center   = input.joystick.downPosition;
        m_joystickWasActive = true;
    }

    // Dragging past the rim pulls the stick along, so reversing direction responds immediately.
    glm::vec2   offset   = input.joystick.position - m_joystick.center;
    const float distance = glm::length(offset);
    if(distance > radius)
    {
        m_joystick.center = input.joystick.position - offset * (radius / distance);
        offset *= radius / distance;
    }
    m_joystick.knob = m_joystick.center + offset;

    glm::vec2   deflection = offset / radius;
    const float amount     = glm::length(deflection);
    if(amount < m_settings.joystickDeadZone)
        return {0.F, 0.F};
    // Rescale so speed starts at 0 at the dead zone edge and reaches 1 at the rim.
    deflection *= (amount - m_settings.joystickDeadZone) / ((1.F - m_settings.joystickDeadZone) * amount);
    return {deflection.x, -deflection.y};  // screen y grows downward
}

void FlyCameraController::Update(Camera& camera, const CameraControlInput& input, float deltaSeconds)
{
    const bool hasTouch = input.joystick.active || input.touchLookDelta.x != 0.F || input.touchLookDelta.y != 0.F;
    if((!input.active && !hasTouch) || !IsFinite(input.move) || !IsFinite(input.lookDelta)
       || !IsFinite(input.wheelDelta) || !IsFinite(input.touchLookDelta) || !IsFinite(input.viewportSize)
       || !IsFinite(input.joystick.downPosition) || !IsFinite(input.joystick.position) || !IsFinite(deltaSeconds))
    {
        return;
    }

    if(hasTouch)
        m_usesTouch = true;

    if(input.active && (input.lookDelta.x != 0.F || input.lookDelta.y != 0.F))
        ApplyLook(camera, input.lookDelta, m_settings.mouseSensitivity);

    const glm::vec2 stick = UpdateTouches(camera, input);

    m_moveSpeed       = glm::clamp(m_moveSpeed * std::pow(m_settings.wheelSpeedMultiplier, input.wheelDelta),
                                   m_settings.minMoveSpeed, m_settings.maxMoveSpeed);
    const float speed = m_moveSpeed * (input.boost ? m_settings.boostMultiplier : 1.F);

    if(deltaSeconds <= 0.F)
        return;

    glm::vec3   move       = input.uiWantsKeyboard ? glm::vec3{0.F} : input.move;
    const float moveLength = glm::length(move);
    if(moveLength > 1.F)
        move /= moveLength;

    const glm::quat orientation = glm::normalize(camera.GetRotation());
    const glm::vec3 forward     = orientation * glm::vec3{0.F, 0.F, -1.F};
    const glm::vec3 right       = orientation * glm::vec3{1.F, 0.F, 0.F};
    glm::vec3       direction   = forward * move.z + right * move.x + glm::vec3{0.F, 1.F, 0.F} * move.y;

    // Keys move at full speed in any combination; the stick scales with its deflection.
    direction += forward * stick.y + right * stick.x;
    const float directionLength = glm::length(direction);
    if(directionLength > 1.F)
        direction /= directionLength;

    camera.SetPosition(camera.GetPosition() + direction * (deltaSeconds * speed));
}

}  // namespace spark::camera
