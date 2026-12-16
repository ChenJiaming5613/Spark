#pragma once

#include <glm/mat4x4.hpp>

namespace spark::render {

struct RenderView
{
    glm::mat4 viewProjection{1.f};
};

}  // namespace spark::render
