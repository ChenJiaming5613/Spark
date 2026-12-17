#pragma once

#include <cmath>

#include <glm/common.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/geometric.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <glm/vector_relational.hpp>

namespace spark::math {

using glm::mat3;
using glm::mat4;
using glm::quat;
using glm::vec2;
using glm::vec3;
using glm::vec4;

using glm::abs;
using glm::angleAxis;
using glm::any;
using glm::clamp;
using glm::conjugate;
using glm::cross;
using glm::degrees;
using glm::determinant;
using glm::dot;
using glm::half_pi;
using glm::length;
using glm::lessThan;
using glm::lookAtRH;
using glm::mat4_cast;
using glm::max;
using glm::min;
using glm::normalize;
using glm::perspectiveRH_ZO;
using glm::pi;
using glm::quat_cast;
using glm::quatLookAtRH;
using glm::radians;
using glm::rotate;
using glm::scale;
using glm::translate;

[[nodiscard]] inline bool IsFinite(float value)
{
    return std::isfinite(value);
}

[[nodiscard]] inline bool IsFinite(const vec2& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y);
}

[[nodiscard]] inline bool IsFinite(const vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

[[nodiscard]] inline bool IsFinite(const quat& value)
{
    return std::isfinite(value.w) && std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}

}  // namespace spark::math
