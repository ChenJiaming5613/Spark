#include "scene_components.h"
#include "math/math.h"

namespace spark::scene {

math::mat4 CalcTRSMatrix(const TransformComponent& transform)
{
    const math::mat4 identity(1.F);
    return math::translate(identity, transform.translation) * math::mat4_cast(transform.rotation)
           * math::scale(identity, transform.scale);
}

}  // namespace spark::scene
