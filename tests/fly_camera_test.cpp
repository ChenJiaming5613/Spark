#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "math/math.h"

#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"

using namespace spark;
using namespace spark::camera;
using Catch::Approx;

namespace {

math::vec3 MoveFromOrigin(math::vec3 move, float deltaSeconds = 1.F)
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    CameraControlInput  input;
    input.move = move;
    controller.Update(camera, input, deltaSeconds);
    return camera.GetPosition();
}

void CheckQuaternionNear(const math::quat& actual, const math::quat& expected)
{
    CHECK(actual.w == Approx(expected.w).margin(1e-5F));
    CHECK(actual.x == Approx(expected.x).margin(1e-5F));
    CHECK(actual.y == Approx(expected.y).margin(1e-5F));
    CHECK(actual.z == Approx(expected.z).margin(1e-5F));
}

}  // namespace

TEST_CASE("Fly controller ignores zero input frames", "[camera][fly]")
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    camera.LookAt({0.F, 0.F, 0.F}, {0.F, 0.F, -1.F});

    const math::vec3 position = camera.GetPosition();
    const math::quat rotation = camera.GetRotation();
    controller.Update(camera, CameraControlInput{}, 1.F);

    CHECK(camera.GetPosition() == position);
    CHECK(camera.GetRotation() == rotation);
    CHECK(controller.GetMoveSpeed() == Approx(5.F));
}

TEST_CASE("Fly controller moves along view, right and world up axes", "[camera][fly]")
{
    CHECK(MoveFromOrigin({0.F, 0.F, 1.F}).z == Approx(-5.F).margin(1e-4F));   // W: forward
    CHECK(MoveFromOrigin({0.F, 0.F, -1.F}).z == Approx(5.F).margin(1e-4F));   // S: backward
    CHECK(MoveFromOrigin({1.F, 0.F, 0.F}).x == Approx(5.F).margin(1e-4F));    // D: right
    CHECK(MoveFromOrigin({-1.F, 0.F, 0.F}).x == Approx(-5.F).margin(1e-4F));  // A: left
    CHECK(MoveFromOrigin({0.F, 1.F, 0.F}).y == Approx(5.F).margin(1e-4F));    // E: world up
    CHECK(MoveFromOrigin({0.F, -1.F, 0.F}).y == Approx(-5.F).margin(1e-4F));  // Q: world down
}

TEST_CASE("Fly displacement is additive over equal total time", "[camera][fly]")
{
    const math::vec3 singleStep = MoveFromOrigin({0.F, 0.F, 1.F}, 1.F);

    PerspectiveCamera   camera;
    FlyCameraController controller;
    CameraControlInput  input;
    input.move = {0.F, 0.F, 1.F};
    controller.Update(camera, input, 0.25F);
    controller.Update(camera, input, 0.25F);
    controller.Update(camera, input, 0.5F);

    CHECK(camera.GetPosition().x == Approx(singleStep.x).margin(1e-5F));
    CHECK(camera.GetPosition().y == Approx(singleStep.y).margin(1e-5F));
    CHECK(camera.GetPosition().z == Approx(singleStep.z).margin(1e-5F));
}

TEST_CASE("Fly look delta is in radians: right yaws right and down pitches down", "[camera][fly]")
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    CameraControlInput  input;
    input.lookDelta = {math::radians(30.F), 0.F};
    controller.Update(camera, input, 0.F);
    const math::vec3 yawed = camera.GetRotation() * math::vec3{0.F, 0.F, -1.F};
    CHECK(yawed.x > 0.F);

    PerspectiveCamera   other;
    FlyCameraController otherController;
    input.lookDelta = {0.F, math::radians(30.F)};
    otherController.Update(other, input, 0.F);
    const math::vec3 pitched = other.GetRotation() * math::vec3{0.F, 0.F, -1.F};
    CHECK(pitched.y < 0.F);
}

TEST_CASE("Fly look is independent of the time step", "[camera][fly]")
{
    const auto rotationAfter = [](float deltaSeconds) {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        CameraControlInput  input;
        input.lookDelta = {math::radians(45.F), 0.F};
        controller.Update(camera, input, deltaSeconds);
        return camera.GetRotation();
    };

    CheckQuaternionNear(rotationAfter(0.01F), rotationAfter(10.F));
}

TEST_CASE("Fly pitch is clamped and diagonal input is capped", "[camera][fly]")
{
    SECTION("pitch limit")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        CameraControlInput  input;
        input.lookDelta = {0.F, 100.F};
        controller.Update(camera, input, 1.F);

        const math::vec3 forward = camera.GetRotation() * math::vec3{0.F, 0.F, -1.F};
        CHECK(forward.y == Approx(std::sin(-math::radians(89.F))).margin(1e-5F));

        controller.Update(camera, input, 1.F);
        const math::vec3 again = camera.GetRotation() * math::vec3{0.F, 0.F, -1.F};
        CHECK(again.y == Approx(forward.y).margin(1e-5F));
    }

    SECTION("diagonal input cannot exceed the configured speed")
    {
        CHECK(math::length(MoveFromOrigin({1.F, 1.F, 1.F})) == Approx(5.F).margin(1e-4F));
    }

    SECTION("analog stick magnitude below 1 scales speed")
    {
        const float partial = math::length(MoveFromOrigin({0.F, 0.F, 0.5F}));
        CHECK(partial > 0.F);
        CHECK(partial < 5.F);
    }
}

TEST_CASE("Fly boost and wheel adjust speed without changing the base", "[camera][fly]")
{
    SECTION("shift boost")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        CameraControlInput  input;
        input.move  = {0.F, 0.F, 1.F};
        input.boost = true;
        controller.Update(camera, input, 1.F);
        CHECK(camera.GetPosition().z == Approx(-20.F).margin(1e-4F));
        CHECK(controller.GetMoveSpeed() == Approx(5.F));
    }

    SECTION("wheel scales and clamps the base speed")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        CameraControlInput  input;
        input.speedDelta = 1.F;
        controller.Update(camera, input, 0.F);
        CHECK(controller.GetMoveSpeed() == Approx(6.25F));

        input.speedDelta = 1000.F;
        controller.Update(camera, input, 0.F);
        CHECK(controller.GetMoveSpeed() == Approx(100.F));

        input.speedDelta = -1000.F;
        controller.Update(camera, input, 0.F);
        CHECK(controller.GetMoveSpeed() == Approx(0.01F));
    }
}

TEST_CASE("Fly stays continuous after LookAt and on zero time steps", "[camera][fly]")
{
    SECTION("first input after LookAt does not snap")
    {
        PerspectiveCamera camera;
        camera.LookAt({0.F, 0.F, 0.F}, {0.F, 0.5F, -1.F});
        const math::quat before = camera.GetRotation();

        FlyCameraController controller;
        CameraControlInput  input;
        input.lookDelta = {math::radians(5.F), 0.F};
        controller.Update(camera, input, 0.F);
        CHECK(math::abs(math::dot(before, camera.GetRotation())) > 0.999F);
    }

    SECTION("zero time step still applies look and wheel")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        CameraControlInput  input;
        input.move       = {0.F, 0.F, 1.F};
        input.lookDelta  = {math::radians(30.F), 0.F};
        input.speedDelta = 1.F;
        controller.Update(camera, input, 0.F);

        CHECK(camera.GetPosition() == math::vec3{0.F});
        CHECK(camera.GetRotation() != math::quat{1.F, 0.F, 0.F, 0.F});
        CHECK(controller.GetMoveSpeed() == Approx(6.25F));
    }
}

TEST_CASE("Fly reset restores the configured home view", "[camera][fly]")
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    const math::vec3    homePosition{1.F, 2.F, 3.F};
    const math::quat    homeRotation = math::angleAxis(0.5F, math::vec3{0.F, 1.F, 0.F});
    controller.SetHomeView(homePosition, homeRotation);
    camera.SetPosition(homePosition);
    camera.SetRotation(homeRotation);

    CameraControlInput input;
    input.move = {0.F, 0.F, 1.F};
    controller.Update(camera, input, 1.F);
    CHECK(camera.GetPosition() != homePosition);

    controller.ResetView(camera);
    CHECK(camera.GetPosition() == homePosition);
    CHECK(camera.GetRotation() == homeRotation);
}
