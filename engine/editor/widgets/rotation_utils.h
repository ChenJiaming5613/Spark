#pragma once

#include <cmath>

#include "math/math.h"

namespace spark::editor::detail {

inline void ExtractYawPitchDegrees(const math::quat& rotation, float& yawDeg, float& pitchDeg)
{
    const math::quat orientation = math::normalize(rotation);
    const math::vec3 forward     = orientation * math::vec3{0.F, 0.F, -1.F};
    const math::vec3 right       = orientation * math::vec3{1.F, 0.F, 0.F};
    yawDeg                       = math::degrees(std::atan2(-right.z, right.x));
    pitchDeg                     = math::degrees(std::asin(math::clamp(forward.y, -1.F, 1.F)));
}

inline math::quat BuildYawPitchRotation(float yawDeg, float pitchDeg)
{
    const float      clampedPitch = math::clamp(pitchDeg, -89.F, 89.F);
    const math::quat yawRot       = math::angleAxis(math::radians(yawDeg), math::vec3{0.F, 1.F, 0.F});
    const math::quat pitchRot     = math::angleAxis(math::radians(clampedPitch), math::vec3{1.F, 0.F, 0.F});
    return math::normalize(yawRot * pitchRot);
}

}  // namespace spark::editor::detail
