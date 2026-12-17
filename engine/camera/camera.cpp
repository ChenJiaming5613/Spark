#include "camera/camera.h"

#include <cassert>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

namespace spark::camera {
namespace {

constexpr float kParallelThreshold = 0.9999F;
constexpr float kZeroLengthSquared = 1e-12F;

bool IsFinite(const glm::vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

bool IsFinite(const glm::quat& value)
{
    return std::isfinite(value.w) && std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

}  // namespace

void Camera::SetPosition(const glm::vec3& position)
{
    if(!IsFinite(position))
    {
        assert(false && "Camera::SetPosition received a non-finite position.");
        return;
    }
    m_position = position;
}

void Camera::SetRotation(const glm::quat& rotation)
{
    if(!IsFinite(rotation) || glm::dot(rotation, rotation) < kZeroLengthSquared)
    {
        assert(false && "Camera::SetRotation received an invalid rotation.");
        return;
    }
    m_rotation = glm::normalize(rotation);
}

void Camera::LookAt(const glm::vec3& eye, const glm::vec3& target)
{
    if(!IsFinite(eye) || !IsFinite(target))
    {
        assert(false && "Camera::LookAt received non-finite points.");
        return;
    }

    const glm::vec3 toTarget        = target - eye;
    const float     distanceSquared = glm::dot(toTarget, toTarget);
    if(distanceSquared < kZeroLengthSquared)
        return;

    const glm::vec3 forward = toTarget / std::sqrt(distanceSquared);
    glm::vec3       up{0.F, 1.F, 0.F};
    if(std::abs(glm::dot(forward, up)) > kParallelThreshold)
        up = glm::vec3{0.F, 0.F, 1.F};

    const glm::quat rotation = glm::quatLookAtRH(forward, up);
    if(!IsFinite(rotation))
    {
        assert(false && "Camera::LookAt failed to build a rotation.");
        return;
    }

    m_position = eye;
    m_rotation = glm::normalize(rotation);
}

glm::vec3 Camera::GetPosition() const
{
    return m_position;
}

glm::quat Camera::GetRotation() const
{
    return m_rotation;
}

glm::mat4 Camera::GetViewMatrix() const
{
    const glm::quat inverseRotation = glm::conjugate(glm::normalize(m_rotation));
    return glm::mat4_cast(inverseRotation) * glm::translate(glm::mat4{1.F}, -m_position);
}

}  // namespace spark::camera
