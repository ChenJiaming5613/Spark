#pragma once
#include <cstdint>

#include "math/math.h"

namespace spark::render {

struct RenderView
{
    math::mat4 viewProjection{1.F};
    math::vec3 cameraPosition{0.F};
    float      exposure = 1.F;
};
}  // namespace spark::render
