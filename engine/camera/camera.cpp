#include "camera/camera.h"

#include <cmath>
#include "math/math.h"
#include "base/log.h"

namespace spark::camera {
namespace {

constexpr float KParallelThreshold = 0.9999F;
constexpr float KZeroLengthSquared = 1e-12F;

}  // namespace

void Camera::SetPosition(const math::vec3& position)
{
    if(!math::IsFinite(position))
    {
        SPARK_LOG_ERROR("Camera::SetPosition received a non-finite position.");
        return;
    }
    m_position = position;
}

void Camera::SetRotation(const math::quat& rotation)
{
    if(!math::IsFinite(rotation) || math::dot(rotation, rotation) < KZeroLengthSquared)
    {
        SPARK_LOG_ERROR("Camera::SetRotation received an invalid rotation.");
        return;
    }
    m_rotation = math::normalize(rotation);
}

void Camera::LookAt(const math::vec3& eye, const math::vec3& target)
{
    if(!math::IsFinite(eye) || !math::IsFinite(target))
    {
        SPARK_LOG_ERROR("Camera::LookAt received non-finite points.");
        return;
    }

    const math::vec3 toTarget        = target - eye;
    const float      distanceSquared = math::dot(toTarget, toTarget);
    if(distanceSquared < KZeroLengthSquared)
        return;

    const math::vec3 forward = toTarget / std::sqrt(distanceSquared);
    math::vec3       up{0.F, 1.F, 0.F};
    if(std::abs(math::dot(forward, up)) > KParallelThreshold)
        up = math::vec3{0.F, 0.F, 1.F};

    const math::quat rotation = math::quatLookAtRH(forward, up);
    if(!math::IsFinite(rotation))
    {
        SPARK_LOG_ERROR("Camera::LookAt failed to build a rotation.");
        return;
    }

    m_position = eye;
    m_rotation = math::normalize(rotation);
}

math::vec3 Camera::GetPosition() const
{
    return m_position;
}

math::quat Camera::GetRotation() const
{
    return m_rotation;
}

math::mat4 Camera::GetViewMatrix() const
{
    const math::quat inverseRotation = math::conjugate(math::normalize(m_rotation));
    return math::mat4_cast(inverseRotation) * math::translate(math::mat4{1.F}, -m_position);
}

}  // namespace spark::camera
