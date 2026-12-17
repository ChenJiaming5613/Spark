#include "camera/perspective_camera.h"

#include <cassert>
#include <cmath>

#include <glm/ext/matrix_clip_space.hpp>

namespace spark::camera {
namespace {

bool IsValid(const PerspectiveDesc& desc)
{
    return std::isfinite(desc.verticalFovRadians) && desc.verticalFovRadians > 0.F
           && desc.verticalFovRadians < glm::pi<float>() && std::isfinite(desc.nearPlane) && desc.nearPlane > 0.F
           && std::isfinite(desc.farPlane) && desc.farPlane > desc.nearPlane;
}

}  // namespace

PerspectiveCamera::PerspectiveCamera(const PerspectiveDesc& desc)
{
    if(IsValid(desc))
    {
        m_perspective = desc;
    }
    else
    {
        assert(false && "Invalid PerspectiveDesc; using defaults.");
    }
}

void PerspectiveCamera::SetPerspective(const PerspectiveDesc& desc)
{
    if(!IsValid(desc))
    {
        assert(false && "PerspectiveCamera::SetPerspective received invalid parameters.");
        return;
    }
    m_perspective = desc;
}

glm::mat4 PerspectiveCamera::GetProjectionMatrix(float aspectRatio) const
{
    if(!std::isfinite(aspectRatio) || aspectRatio <= 0.F)
    {
        assert(false && "PerspectiveCamera requires a finite positive aspect ratio.");
        return glm::mat4{1.F};
    }

    glm::mat4 projection =
        glm::perspectiveRH_ZO(m_perspective.verticalFovRadians, aspectRatio, m_perspective.nearPlane, m_perspective.farPlane);
    projection[1][1] *= -1.F;
    return projection;
}

}  // namespace spark::camera
