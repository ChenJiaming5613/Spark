#include "scene_components.h"
#include <glm/gtc/matrix_transform.hpp>

namespace spark::scene {

glm::mat4 CalcTRSMatrix(const TransformComponent& transform)
{
    const glm::mat4 identity(1.F);
    return glm::translate(identity, transform.translation) * glm::mat4_cast(transform.rotation)
           * glm::scale(identity, transform.scale);
}

}  // namespace spark::scene
