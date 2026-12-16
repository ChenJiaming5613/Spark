#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "scene/scene.h"

using namespace spark::scene;

TEST_CASE("Scene propagates root and ancestor transforms without accumulation", "[scene]")
{
    Scene scene;
    auto  root = scene.GetRootNode();
    CHECK(scene.GetTransformStorage().GetActiveCount() == 1);
    CHECK(root->GetWorldTransform() == glm::mat4(1));
    scene.UpdateTransforms();
    scene.UpdateTransforms();
    CHECK(root->GetWorldTransform() == glm::mat4(1));
    CHECK_FALSE(scene.CreateNode(nullptr));

    auto car   = scene.CreateNode();
    auto wheel = scene.CreateNode(car.Get());
    CHECK(car->GetParent() == root.Get());
    root->GetTransform().translation.x  = 1;
    car->GetTransform().translation.x   = 10;
    wheel->GetTransform().translation.x = 2;
    scene.UpdateTransforms();
    CHECK(wheel->GetWorldTransform()[3].x == 13);

    car->GetTransform().rotation = glm::angleAxis(glm::radians(90.f), glm::vec3(0, 0, 1));
    scene.UpdateTransforms();
    CHECK(wheel->GetWorldTransform()[3].x == Catch::Approx(11));
    CHECK(wheel->GetWorldTransform()[3].y == Catch::Approx(2));
    car->GetTransform().scale = {3, 4, 5};
    scene.UpdateTransforms();
    CHECK(wheel->GetWorldTransform()[3].y == Catch::Approx(6));
    const auto previous = wheel->GetWorldTransform();
    scene.UpdateTransforms();
    CHECK(wheel->GetWorldTransform() == previous);
}
