#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace spark::camera {

class Camera
{
public:
    virtual ~Camera() = default;

    void SetPosition(const glm::vec3& position);
    void SetRotation(const glm::quat& rotation);
    void LookAt(const glm::vec3& eye, const glm::vec3& target);

    [[nodiscard]] glm::vec3         GetPosition() const;
    [[nodiscard]] glm::quat         GetRotation() const;
    [[nodiscard]] glm::mat4         GetViewMatrix() const;
    [[nodiscard]] virtual glm::mat4 GetProjectionMatrix(float aspectRatio) const = 0;

private:
    glm::vec3 m_position{0.F};
    glm::quat m_rotation{1.F, 0.F, 0.F, 0.F};
};

}  // namespace spark::camera
