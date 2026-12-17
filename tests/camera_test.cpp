#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "camera/perspective_camera.h"

using namespace spark::camera;
using Catch::Approx;

namespace {

void CheckMatrixNear(const glm::mat4& actual, const glm::mat4& expected, float tolerance = 1e-5F)
{
    for(int column = 0; column < 4; ++column)
        for(int row = 0; row < 4; ++row)
            CHECK(actual[column][row] == Approx(expected[column][row]).margin(tolerance));
}

}  // namespace

TEST_CASE("Camera defaults to identity pose", "[camera]")
{
    const PerspectiveCamera camera;
    CHECK(camera.GetPosition() == glm::vec3{0.F});
    CHECK(camera.GetRotation() == glm::quat{1.F, 0.F, 0.F, 0.F});
    CheckMatrixNear(camera.GetViewMatrix(), glm::mat4{1.F});
}

TEST_CASE("LookAt matches glm lookAtRH and maps the eye to the origin", "[camera]")
{
    const glm::vec3 eye{1.12F, -1.08F, 2.85F};
    const glm::vec3 target{0.14F, -0.10F, 0.F};

    PerspectiveCamera camera;
    camera.LookAt(eye, target);

    CHECK(camera.GetPosition() == eye);
    CheckMatrixNear(camera.GetViewMatrix(), glm::lookAtRH(eye, target, glm::vec3{0.F, 1.F, 0.F}));

    const glm::vec4 viewEye = camera.GetViewMatrix() * glm::vec4{eye, 1.F};
    CHECK(glm::length(glm::vec3{viewEye}) == Approx(0.F).margin(1e-5F));
}

TEST_CASE("LookAt handles collinear and coincident points", "[camera]")
{
    PerspectiveCamera camera;

    SECTION("view direction parallel to world +Y")
    {
        camera.LookAt({0.F, 0.F, 0.F}, {0.F, 1.F, 0.F});
        const glm::mat4 view = camera.GetViewMatrix();
        for(int column = 0; column < 4; ++column)
            for(int row = 0; row < 4; ++row)
                CHECK(std::isfinite(view[column][row]));
        CHECK(glm::abs(glm::length(camera.GetRotation()) - 1.F) < 1e-5F);
    }

    SECTION("view direction anti-parallel to world +Y")
    {
        camera.LookAt({0.F, 0.F, 0.F}, {0.F, -1.F, 0.F});
        const glm::mat4 view = camera.GetViewMatrix();
        for(int column = 0; column < 4; ++column)
            for(int row = 0; row < 4; ++row)
                CHECK(std::isfinite(view[column][row]));
    }

    SECTION("coincident eye and target keep the previous pose")
    {
        camera.LookAt({1.F, 2.F, 3.F}, {0.F, 0.F, 0.F});
        const glm::vec3 position = camera.GetPosition();
        const glm::quat rotation = camera.GetRotation();
        camera.LookAt({1.F, 2.F, 3.F}, {1.F, 2.F, 3.F});
        CHECK(camera.GetPosition() == position);
        CHECK(camera.GetRotation() == rotation);
    }
}

TEST_CASE("Perspective projection uses zero-to-one depth and one Y flip", "[camera]")
{
    PerspectiveCamera camera;
    const float       fov = glm::radians(60.F);
    camera.SetPerspective({fov, 0.1F, 100.F});

    const glm::mat4 projection = camera.GetProjectionMatrix(1.5F);
    const glm::vec4 nearClip   = projection * glm::vec4{0.F, 0.F, -0.1F, 1.F};
    const glm::vec4 farClip    = projection * glm::vec4{0.F, 0.F, -100.F, 1.F};
    CHECK(nearClip.z / nearClip.w == Approx(0.F).margin(1e-6F));
    CHECK(farClip.z / farClip.w == Approx(1.F).margin(1e-6F));

    glm::mat4 expected = glm::perspectiveRH_ZO(fov, 1.5F, 0.1F, 100.F);
    expected[1][1] *= -1.F;
    CheckMatrixNear(projection, expected, 1e-6F);

    const glm::vec4 upperPoint = projection * glm::vec4{0.F, 1.F, -1.F, 1.F};
    CHECK(upperPoint.y < 0.F);
}

TEST_CASE("Aspect ratio changes only the horizontal projection scale", "[camera]")
{
    PerspectiveCamera camera;
    const glm::mat4   narrow = camera.GetProjectionMatrix(1.F);
    const glm::mat4   wide   = camera.GetProjectionMatrix(2.F);
    CHECK(narrow[0][0] == Approx(2.F * wide[0][0]).margin(1e-6F));
    CHECK(narrow[1][1] == Approx(wide[1][1]).margin(1e-6F));
    CHECK(narrow[2][2] == Approx(wide[2][2]).margin(1e-6F));
}
