#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"

using namespace spark::camera;
using Catch::Approx;

namespace {

CameraControlInput ActiveInput()
{
    CameraControlInput input;
    input.active = true;
    return input;
}

glm::vec3 MoveFromOrigin(glm::vec3 move, float deltaSeconds = 1.F)
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    CameraControlInput  input = ActiveInput();
    input.move                = move;
    controller.Update(camera, input, deltaSeconds);
    return camera.GetPosition();
}

void CheckQuaternionNear(const glm::quat& actual, const glm::quat& expected)
{
    CHECK(actual.w == Approx(expected.w).margin(1e-5F));
    CHECK(actual.x == Approx(expected.x).margin(1e-5F));
    CHECK(actual.y == Approx(expected.y).margin(1e-5F));
    CHECK(actual.z == Approx(expected.z).margin(1e-5F));
}

}  // namespace

TEST_CASE("Fly controller ignores inactive frames", "[camera][fly]")
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    camera.LookAt({0.F, 0.F, 0.F}, {0.F, 0.F, -1.F});

    const glm::vec3 position = camera.GetPosition();
    const glm::quat rotation = camera.GetRotation();
    auto            input    = ActiveInput();
    input.active             = false;
    input.move               = {0.F, 0.F, 1.F};
    input.lookDelta          = {100.F, 100.F};
    input.wheelDelta         = 2.F;
    controller.Update(camera, input, 1.F);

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
    const glm::vec3 singleStep = MoveFromOrigin({0.F, 0.F, 1.F}, 1.F);

    PerspectiveCamera   camera;
    FlyCameraController controller;
    auto                input = ActiveInput();
    input.move                = {0.F, 0.F, 1.F};
    controller.Update(camera, input, 0.25F);
    controller.Update(camera, input, 0.25F);
    controller.Update(camera, input, 0.5F);

    CHECK(camera.GetPosition().x == Approx(singleStep.x).margin(1e-5F));
    CHECK(camera.GetPosition().y == Approx(singleStep.y).margin(1e-5F));
    CHECK(camera.GetPosition().z == Approx(singleStep.z).margin(1e-5F));
}

TEST_CASE("Fly mouse right yaws right and mouse down pitches down", "[camera][fly]")
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    auto                input = ActiveInput();
    input.lookDelta           = {100.F, 0.F};
    controller.Update(camera, input, 0.F);
    const glm::vec3 yawed = camera.GetRotation() * glm::vec3{0.F, 0.F, -1.F};
    CHECK(yawed.x > 0.F);

    PerspectiveCamera   other;
    FlyCameraController otherController;
    input.lookDelta = {0.F, 100.F};
    otherController.Update(other, input, 0.F);
    const glm::vec3 pitched = other.GetRotation() * glm::vec3{0.F, 0.F, -1.F};
    CHECK(pitched.y < 0.F);
}

TEST_CASE("Fly mouse look is independent of the time step", "[camera][fly]")
{
    const auto rotationAfter = [](float deltaSeconds) {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        auto                input = ActiveInput();
        input.lookDelta           = {120.F, 0.F};
        controller.Update(camera, input, deltaSeconds);
        return camera.GetRotation();
    };

    CheckQuaternionNear(rotationAfter(0.01F), rotationAfter(10.F));
}

TEST_CASE("Fly pitch is clamped and diagonally capped", "[camera][fly]")
{
    SECTION("pitch limit")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        auto                input = ActiveInput();
        input.lookDelta           = {0.F, 100000.F};
        controller.Update(camera, input, 1.F);

        const glm::vec3 forward = camera.GetRotation() * glm::vec3{0.F, 0.F, -1.F};
        CHECK(forward.y == Approx(std::sin(-glm::radians(89.F))).margin(1e-5F));

        controller.Update(camera, input, 1.F);
        const glm::vec3 again = camera.GetRotation() * glm::vec3{0.F, 0.F, -1.F};
        CHECK(again.y == Approx(forward.y).margin(1e-5F));
    }

    SECTION("diagonal input cannot exceed the configured speed")
    {
        CHECK(glm::length(MoveFromOrigin({1.F, 1.F, 1.F})) == Approx(5.F).margin(1e-4F));
    }
}

TEST_CASE("Fly boost and wheel adjust speed without changing the base", "[camera][fly]")
{
    SECTION("shift boost")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        auto                input = ActiveInput();
        input.move                = {0.F, 0.F, 1.F};
        input.boost               = true;
        controller.Update(camera, input, 1.F);
        CHECK(camera.GetPosition().z == Approx(-20.F).margin(1e-4F));
        CHECK(controller.GetMoveSpeed() == Approx(5.F));
    }

    SECTION("wheel scales and clamps the base speed")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        auto                input = ActiveInput();
        input.wheelDelta          = 1.F;
        controller.Update(camera, input, 0.F);
        CHECK(controller.GetMoveSpeed() == Approx(6.25F));

        input.wheelDelta = 1000.F;
        controller.Update(camera, input, 0.F);
        CHECK(controller.GetMoveSpeed() == Approx(100.F));

        input.wheelDelta = -1000.F;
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
        const glm::quat before = camera.GetRotation();

        FlyCameraController controller;
        auto                input = ActiveInput();
        input.lookDelta           = {5.F, 0.F};
        controller.Update(camera, input, 0.F);
        CHECK(glm::abs(glm::dot(before, camera.GetRotation())) > 0.999F);
    }

    SECTION("zero time step still applies look and wheel")
    {
        PerspectiveCamera   camera;
        FlyCameraController controller;
        auto                input = ActiveInput();
        input.move                = {0.F, 0.F, 1.F};
        input.lookDelta           = {100.F, 0.F};
        input.wheelDelta          = 1.F;
        controller.Update(camera, input, 0.F);

        CHECK(camera.GetPosition() == glm::vec3{0.F});
        CHECK(camera.GetRotation() != glm::quat{1.F, 0.F, 0.F, 0.F});
        CHECK(controller.GetMoveSpeed() == Approx(6.25F));
    }
}

namespace {

CameraControlInput TouchInput(glm::vec2 downPosition, glm::vec2 fingerPosition)
{
    CameraControlInput input;
    input.active                = true;
    input.viewportSize          = {800.F, 600.F};
    input.joystick.active       = true;
    input.joystick.downPosition = downPosition;
    input.joystick.position     = fingerPosition;
    return input;
}

glm::vec3 TouchMovement(glm::vec2 offset)
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    const glm::vec2     down{100.F, 300.F};
    controller.Update(camera, TouchInput(down, down + offset), 1.F);
    return camera.GetPosition();
}

}  // namespace

TEST_CASE("Fly virtual joystick maps screen directions to camera movement", "[camera][fly]")
{
    // Radius is clamp(0.15 * min(800, 600), 40, 120) == 90 points.
    CHECK(TouchMovement({0.F, -90.F}).z == Approx(-5.F).margin(1e-4F));  // up: forward
    CHECK(TouchMovement({0.F, 90.F}).z == Approx(5.F).margin(1e-4F));    // down: backward
    CHECK(TouchMovement({90.F, 0.F}).x == Approx(5.F).margin(1e-4F));    // right: strafe right
    CHECK(TouchMovement({-90.F, 0.F}).x == Approx(-5.F).margin(1e-4F));  // left: strafe left
}

TEST_CASE("Fly joystick has a dead zone and clamps past the rim", "[camera][fly]")
{
    CHECK(TouchMovement({0.F, -5.F}) == glm::vec3{0.F});  // inside the 8% dead zone

    const glm::vec3 far = TouchMovement({0.F, -500.F});
    CHECK(glm::length(far) == Approx(5.F).margin(1e-4F));  // full speed, never faster

    PerspectiveCamera   camera;
    FlyCameraController controller;
    const glm::vec2     down{100.F, 300.F};
    controller.Update(camera, TouchInput(down, down + glm::vec2{0.F, -30.F}), 1.F);
    const float partialSpeed = glm::length(camera.GetPosition());
    CHECK(partialSpeed > 0.F);
    CHECK(partialSpeed < 5.F);
    CHECK(controller.UsesTouch());
}

TEST_CASE("Fly touch look and joystick work together and ignore ImGui keyboard", "[camera][fly]")
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    auto                input = TouchInput({100.F, 300.F}, {100.F, 210.F});
    input.move                = {0.F, 0.F, 1.F};
    input.uiWantsKeyboard     = true;  // keyboard is suppressed
    input.touchLookDelta      = {100.F, 0.F};
    controller.Update(camera, input, 1.F);

    const glm::vec3 forward = camera.GetRotation() * glm::vec3{0.F, 0.F, -1.F};
    CHECK(forward.x > 0.F);                // right-half finger yawed the view
    CHECK(camera.GetPosition().z < 0.F);   // joystick still moves forward
    CHECK(camera.GetPosition().z > -5.F);  // keyboard contribution was dropped
}

TEST_CASE("Fly reset restores the configured home view", "[camera][fly]")
{
    PerspectiveCamera   camera;
    FlyCameraController controller;
    const glm::vec3     homePosition{1.F, 2.F, 3.F};
    const glm::quat     homeRotation = glm::angleAxis(0.5F, glm::vec3{0.F, 1.F, 0.F});
    controller.SetHomeView(homePosition, homeRotation);
    camera.SetPosition(homePosition);
    camera.SetRotation(homeRotation);

    auto input = TouchInput({100.F, 300.F}, {100.F, 210.F});
    controller.Update(camera, input, 1.F);
    CHECK(camera.GetPosition() != homePosition);

    controller.ResetView(camera);
    CHECK(camera.GetPosition() == homePosition);
    CHECK(camera.GetRotation() == homeRotation);
}
