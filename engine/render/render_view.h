#pragma once
#include <cstdint>

#include <glm/mat4x4.hpp>

namespace spark::render {

enum class ShadingMode : uint8_t
{
    Unlit,
    VertexColor,
    WorldNormal
};

struct RenderView
{
    glm::mat4   viewProjection{1.f};
    ShadingMode shadingMode = ShadingMode::Unlit;
};

}  // namespace spark::render
