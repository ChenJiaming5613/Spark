#pragma once

#include <glm/mat4x4.hpp>
#include <glm/gtc/quaternion.hpp>
#include "resource_data.h"

namespace spark::scene {

struct TransformComponent
{
    glm::vec3 translation{0.F};
    glm::quat rotation{1.F, 0.F, 0.F, 0.F};
    glm::vec3 scale{1.F};
};

glm::mat4 CalcTRSMatrix(const TransformComponent& transform);

struct WorldTransformComponent
{
    glm::mat4 matrix{1.F};
};

struct DirectionalLightComponent
{
    glm::vec3 color{1.F};
    float     intensity = 1.F;
};

struct StaticMeshComponent
{
    MeshID     mesh;
    MaterialID material;
};

}  // namespace spark::scene
