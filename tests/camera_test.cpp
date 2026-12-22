#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "math/math.h"

#include "camera/perspective_camera.h"

using namespace spark;
using namespace spark::camera;
using Catch::Approx;

namespace {

void CheckMatrixNear(const math::mat4& actual, const math::mat4& expected, float tolerance = 1e-5F)
{
    for(int column = 0; column < 4; ++column)
        for(int row = 0; row < 4; ++row)
            CHECK(actual[column][row] == Approx(expected[column][row]).margin(tolerance));
}

}  // namespace

TEST_CASE("Camera defaults to identity pose", "[camera]")
{
    const PerspectiveCamera camera;
    CHECK(camera.GetPosition() == math::vec3{0.F});
    CHECK(camera.GetRotation() == math::quat{1.F, 0.F, 0.F, 0.F});
    CheckMatrixNear(camera.GetViewMatrix(), math::mat4{1.F});
}

TEST_CASE("LookAt matches glm lookAtRH and maps the eye to the origin", "[camera]")
{
    const math::vec3 eye{1.12F, -1.08F, 2.85F};
    const math::vec3 target{0.14F, -0.10F, 0.F};

    PerspectiveCamera camera;
    camera.LookAt(eye, target);

    CHECK(camera.GetPosition() == eye);
    CheckMatrixNear(camera.GetViewMatrix(), math::lookAtRH(eye, target, math::vec3{0.F, 1.F, 0.F}));

    const math::vec4 viewEye = camera.GetViewMatrix() * math::vec4{eye, 1.F};
    CHECK(math::length(math::vec3{viewEye}) == Approx(0.F).margin(1e-5F));
}

TEST_CASE("LookAt handles collinear and coincident points", "[camera]")
{
    PerspectiveCamera camera;

    SECTION("view direction parallel to world +Y")
    {
        camera.LookAt({0.F, 0.F, 0.F}, {0.F, 1.F, 0.F});
        const math::mat4 view = camera.GetViewMatrix();
        for(int column = 0; column < 4; ++column)
            for(int row = 0; row < 4; ++row)
                CHECK(std::isfinite(view[column][row]));
        CHECK(math::abs(math::length(camera.GetRotation()) - 1.F) < 1e-5F);
    }

    SECTION("view direction anti-parallel to world +Y")
    {
        camera.LookAt({0.F, 0.F, 0.F}, {0.F, -1.F, 0.F});
        const math::mat4 view = camera.GetViewMatrix();
        for(int column = 0; column < 4; ++column)
            for(int row = 0; row < 4; ++row)
                CHECK(std::isfinite(view[column][row]));
    }

    SECTION("coincident eye and target keep the previous pose")
    {
        camera.LookAt({1.F, 2.F, 3.F}, {0.F, 0.F, 0.F});
        const math::vec3 position = camera.GetPosition();
        const math::quat rotation = camera.GetRotation();
        camera.LookAt({1.F, 2.F, 3.F}, {1.F, 2.F, 3.F});
        CHECK(camera.GetPosition() == position);
        CHECK(camera.GetRotation() == rotation);
    }
}

TEST_CASE("Perspective projection uses zero-to-one depth and one Y flip", "[camera]")
{
    PerspectiveCamera camera;
    const float       fov = math::radians(60.F);
    camera.SetPerspective({fov, 0.1F, 100.F});

    const math::mat4 projection = camera.GetProjectionMatrix(1.5F);
    const math::vec4 nearClip   = projection * math::vec4{0.F, 0.F, -0.1F, 1.F};
    const math::vec4 farClip    = projection * math::vec4{0.F, 0.F, -100.F, 1.F};
    CHECK(nearClip.z / nearClip.w == Approx(0.F).margin(1e-6F));
    CHECK(farClip.z / farClip.w == Approx(1.F).margin(1e-6F));

    math::mat4 expected = math::perspectiveRH_ZO(fov, 1.5F, 0.1F, 100.F);
    expected[1][1] *= -1.F;
    CheckMatrixNear(projection, expected, 1e-6F);

    const math::vec4 upperPoint = projection * math::vec4{0.F, 1.F, -1.F, 1.F};
    CHECK(upperPoint.y < 0.F);
}

TEST_CASE("Aspect ratio changes only the horizontal projection scale", "[camera]")
{
    PerspectiveCamera camera;
    const math::mat4  narrow = camera.GetProjectionMatrix(1.F);
    const math::mat4  wide   = camera.GetProjectionMatrix(2.F);
    CHECK(narrow[0][0] == Approx(2.F * wide[0][0]).margin(1e-6F));
    CHECK(narrow[1][1] == Approx(wide[1][1]).margin(1e-6F));
    CHECK(narrow[2][2] == Approx(wide[2][2]).margin(1e-6F));
}

TEST_CASE("PerspectiveCamera exposes its current projection parameters", "[camera]")
{
    const PerspectiveCameraDesc desc{.fovY = math::radians(45.F), .near = 0.25F, .far = 250.F};
    PerspectiveCamera           camera;
    camera.SetPerspective(desc);
    CHECK(camera.GetPerspective().fovY == Approx(desc.fovY));
    CHECK(camera.GetPerspective().near == Approx(desc.near));
    CHECK(camera.GetPerspective().far == Approx(desc.far));
}
