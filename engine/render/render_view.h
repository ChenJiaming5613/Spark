#pragma once
#include <cstdint>

#include <glm/mat4x4.hpp>

namespace spark::render {

struct RenderView
{
    glm::mat4 viewProjection{1.F};
    glm::vec3 cameraPosition{0.F, 100.F, 0.F};
    float     exposure = 1.F;
};
}  // namespace spark::render
