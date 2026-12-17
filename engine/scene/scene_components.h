#pragma once

#include "math/math.h"
#include "resource_data.h"

namespace spark::scene {

struct TransformComponent
{
    math::vec3 translation{0.F};
    math::quat rotation{1.F, 0.F, 0.F, 0.F};
    math::vec3 scale{1.F};
};

math::mat4 CalcTRSMatrix(const TransformComponent& transform);

struct WorldTransformComponent
{
    math::mat4 matrix{1.F};
};

struct DirectionalLightComponent
{
    math::vec3 color{1.F};
    float      intensity = 1.F;
};

struct StaticMeshComponent
{
    MeshID     mesh;
    MaterialID material;
};

}  // namespace spark::scene
