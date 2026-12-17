#pragma once

#include "resource_data.h"
#include "transform.h"

namespace spark::scene {

struct WorldTransformComponent
{
    glm::mat4 matrix{1.f};
};

struct StaticMeshComponent
{
    MeshID     mesh;
    MaterialID material;
};

}  // namespace spark::scene
