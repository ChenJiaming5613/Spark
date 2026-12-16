#pragma once
#include "resource_id.h"
#include <glm/vec4.hpp>
#include <string>
namespace spark::scene {
struct MaterialData
{
    std::string name;
    glm::vec4   baseColorFactor{1.f};
    TextureID   baseColorTexture;
};
}  // namespace spark::scene
