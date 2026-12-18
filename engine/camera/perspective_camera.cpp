#include "camera/perspective_camera.h"

#include <cassert>
#include "math/math.h"

namespace spark::camera {
namespace {

bool IsValid(const PerspectiveCameraDesc& desc)
{
    return std::isfinite(desc.fovY) && desc.fovY > 0.F && desc.fovY < math::pi<float>() && std::isfinite(desc.near)
           && desc.near > 0.F && std::isfinite(desc.far) && desc.far > desc.near;
}

}  // namespace

PerspectiveCamera::PerspectiveCamera(const PerspectiveCameraDesc& desc)
{
    if(IsValid(desc))
    {
        m_desc = desc;
    }
    else
    {
        assert(false && "Invalid PerspectiveDesc; using defaults.");
    }
}

void PerspectiveCamera::SetPerspective(const PerspectiveCameraDesc& desc)
{
    if(!IsValid(desc))
    {
        assert(false && "PerspectiveCamera::SetPerspective received invalid parameters.");
        return;
    }
    m_desc = desc;
}

math::mat4 PerspectiveCamera::GetProjectionMatrix(float aspectRatio) const
{
    if(!std::isfinite(aspectRatio) || aspectRatio <= 0.F)
    {
        assert(false && "PerspectiveCamera requires a finite positive aspect ratio.");
        return math::mat4{1.F};
    }

    math::mat4 projection = math::perspectiveRH_ZO(m_desc.fovY, aspectRatio, m_desc.near, m_desc.far);
    projection[1][1] *= -1.F;
    return projection;
}

}  // namespace spark::camera
