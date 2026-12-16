#pragma once

#include "resource_data.h"
#include "transform.h"

namespace spark::scene {

struct WorldTransformComponent
{
    glm::mat4 matrix{1.f};
};

struct MeshComponent
{
    MeshID mesh;
};

}  // namespace spark::scene
