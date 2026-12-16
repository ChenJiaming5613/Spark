#include "transform.h"

#include <glm/gtc/matrix_transform.hpp>

namespace spark::scene {

glm::mat4 TransformComponent::ToMatrix() const
{
    const glm::mat4 identity(1.f);
    return glm::translate(identity, translation) * glm::mat4_cast(rotation) * glm::scale(identity, scale);
}

}  // namespace spark::scene
