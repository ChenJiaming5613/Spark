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

    // Checks the CPU payload. Cross-resource references are validated in context.
    [[nodiscard]] bool IsValid() const;
};
}  // namespace spark::scene
