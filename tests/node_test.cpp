#include <catch2/catch_test_macros.hpp>

#include "scene/scene.h"

using namespace spark::scene;

TEST_CASE("Node hierarchy rejects invalid attachments and preserves insertion order", "[scene]")
{
    Scene scene;
    Scene other;
    auto  root  = scene.GetRootNode();
    auto  a     = scene.CreateNode();
    auto  b     = scene.CreateNode();
    auto  child = scene.CreateNode(a.Get());
    REQUIRE(root);
    REQUIRE(a);
    REQUIRE(b);
    REQUIRE(child);
    CHECK(root->GetParent() == nullptr);
    CHECK(a->GetParent() == root.Get());
    CHECK(child->GetParent() == a.Get());
    CHECK(scene.GetTransformStorage().IsAllocated(child->GetTransformIndex()));
    CHECK(child->GetTransform().ToMatrix() == glm::mat4(1));
    REQUIRE(root->GetChildren().size() == 2);
    CHECK(root->GetChildren()[0] == a);
    CHECK(root->GetChildren()[1] == b);
    REQUIRE(a->GetChildren().size() == 1);
    CHECK(a->GetChildren()[0] == child);
    CHECK_FALSE(a->AddChild(root));
    CHECK_FALSE(a->AddChild(a));
    CHECK_FALSE(a->AddChild({}));
    CHECK_FALSE(a->AddChild(child));
    CHECK_FALSE(b->AddChild(child));
    auto foreign = other.CreateNode();
    CHECK_FALSE(a->AddChild(foreign));
    CHECK_FALSE(scene.CreateNode(foreign.Get()));
    CHECK(foreign->GetParent() == other.GetRootNode().Get());
    CHECK_FALSE(root->RemoveChild(child.Get()));
    CHECK_FALSE(root->RemoveChild(nullptr));
    auto subtree = root->RemoveChild(a.Get());
    CHECK(subtree == a);
    CHECK(a->GetParent() == nullptr);
    CHECK_FALSE(child->AddChild(a));
    REQUIRE(root->GetChildren().size() == 1);
    CHECK(root->GetChildren()[0] == b);
}

TEST_CASE("Detached nodes retain local transforms and slots for the lifetime of their handles", "[scene]")
{
    Scene scene;
    auto  root                           = scene.GetRootNode();
    auto  parent                         = scene.CreateNode();
    auto  child                          = scene.CreateNode(parent.Get());
    auto  grandchild                     = scene.CreateNode(child.Get());
    parent->GetTransform().translation.x = 10;
    child->GetTransform().translation.x  = 2;
    scene.UpdateTransforms();
    CHECK(grandchild->GetWorldTransform()[3].x == 12);
    auto detached = root->RemoveChild(parent.Get());
    REQUIRE(detached);
    parent->GetTransform().translation.x = 20;
    scene.UpdateTransforms();
    CHECK(grandchild->GetWorldTransform()[3].x == 12);
    CHECK(child->GetTransform().translation.x == 2);
    REQUIRE(root->AddChild(detached));
    scene.UpdateTransforms();
    CHECK(grandchild->GetWorldTransform()[3].x == 22);

    const auto parentIndex = parent->GetTransformIndex();
    detached               = root->RemoveChild(parent.Get());
    detached.Reset();
    CHECK(scene.GetTransformStorage().IsAllocated(parentIndex));
    parent.Reset();
    CHECK_FALSE(scene.GetTransformStorage().IsAllocated(parentIndex));
    CHECK(child->GetParent() == nullptr);
    grandchild.Reset();
    child.Reset();
    CHECK(scene.GetTransformStorage().GetActiveCount() == 1);
}
