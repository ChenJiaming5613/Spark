#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace spark::render {

struct Vertex
{
    glm::vec3 position{0.f};
    glm::vec3 normal{0.f, 1.f, 0.f};
    glm::vec4 tangent{1.f, 0.f, 0.f, 1.f};
    glm::vec2 texCoord{0.f};
    glm::vec4 color{1.f};
};

}  // namespace spark::render
