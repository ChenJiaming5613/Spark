#pragma once

#include "math/math.h"

namespace spark::camera {

class Camera
{
public:
    virtual ~Camera() = default;

    void SetPosition(const math::vec3& position);
    void SetRotation(const math::quat& rotation);
    void LookAt(const math::vec3& eye, const math::vec3& target);

    [[nodiscard]] math::vec3         GetPosition() const;
    [[nodiscard]] math::quat         GetRotation() const;
    [[nodiscard]] math::mat4         GetViewMatrix() const;
    [[nodiscard]] virtual math::mat4 GetProjectionMatrix(float aspectRatio) const = 0;

private:
    math::vec3 m_position{0.F};
    math::quat m_rotation{1.F, 0.F, 0.F, 0.F};
};

}  // namespace spark::camera
