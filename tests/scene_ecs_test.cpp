#include <catch2/catch_test_macros.hpp>

#include "scene/scene.h"
#include "scene/scene_components.h"

using namespace spark::scene;

namespace {
struct Marker
{
    int value;
};
}  // namespace

TEST_CASE("Flecs component changes preserve and release node references", "[scene]")
{
    Scene scene;
    auto  root     = scene.GetRootNode();
    auto  ordinary = scene.CreateEntity();
    ordinary.destruct();
    CHECK(scene.GetTransformStorage().GetActiveCount() == 1);
    auto first  = scene.CreateEntity();
    auto second = scene.CreateEntity();
    CHECK(scene.GetTransformStorage().GetActiveCount() == 1);
    auto       node  = scene.CreateNode();
    const auto index = node->GetTransformIndex();
    first.set<NodeComponent>({node});
    second.set<NodeComponent>({node});
    first.set<Marker>({42});
    REQUIRE(first.get<Marker>().value == 42);
    first.remove<Marker>();
    node->GetTransform().translation.x = 5;
    scene.UpdateTransforms();
    CHECK(first.get<NodeComponent>().node == second.get<NodeComponent>().node);
    CHECK(first.get<NodeComponent>().node->GetWorldTransform()[3].x == 5);
    CHECK(root->RemoveChild(node.Get()) == node);
    node.Reset();
    first.destruct();
    CHECK(scene.GetTransformStorage().IsAllocated(index));
    second.set<NodeComponent>({root});
    CHECK_FALSE(scene.GetTransformStorage().IsAllocated(index));

    auto removedNode = scene.CreateNode();
    second.set<NodeComponent>({removedNode});
    CHECK(root->RemoveChild(removedNode.Get()) == removedNode);
    removedNode.Reset();
    second.remove<NodeComponent>();
    CHECK(scene.GetTransformStorage().GetActiveCount() == 1);
    second.destruct();
}

TEST_CASE("Scenes own independent worlds and release attached components at shutdown", "[scene]")
{
    Scene one;
    Scene two;
    auto  a = one.CreateNode();
    auto  b = two.CreateNode();
    CHECK(a->GetTransformIndex() == b->GetTransformIndex());
    auto entity = one.CreateEntity();
    auto other  = two.CreateEntity();
    entity.set<NodeComponent>({a});
    CHECK_FALSE(other.has<NodeComponent>());
    a->GetTransform().translation.y = 3;
    one.UpdateTransforms();
    two.UpdateTransforms();
    CHECK(a->GetWorldTransform()[3].y == 3);
    CHECK(b->GetWorldTransform()[3].y == 0);
}
