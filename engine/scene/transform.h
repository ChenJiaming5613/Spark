#pragma once

#include <glm/mat4x4.hpp>
#include <glm/gtc/quaternion.hpp>

namespace spark::scene {

struct TransformComponent
{
    glm::vec3 translation{0.f};
    glm::quat rotation{1.f, 0.f, 0.f, 0.f};
    glm::vec3 scale{1.f};

    [[nodiscard]] glm::mat4 ToMatrix() const;
};

}  // namespace spark::scene
