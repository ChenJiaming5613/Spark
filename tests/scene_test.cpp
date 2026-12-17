#include <catch2/catch_test_macros.hpp>

#include "math/math.h"
#include "scene/scene_system.h"

using namespace spark;
using namespace spark::scene;

TEST_CASE("The world owns entities and mixed hierarchy depth follows reparenting", "[scene]")
{
    Scene scene;
    auto  root     = scene.GetRootEntity();
    auto  ordinary = scene.GetWorld().entity();
    CHECK_FALSE(ordinary.has<TransformComponent>());
    auto make = [&](flecs::entity parent, float x) {
        auto e = scene.CreateEntity(parent);
        REQUIRE(e.is_alive());
        e.get_mut<TransformComponent>().translation.x = x;
        return e;
    };
    auto a = make(root, 1);
    auto b = make(root, 10);
    auto c = make(a, 2);
    auto d = make(c, 3);
    CHECK_FALSE(a.has<flecs::Parent>());
    CHECK(c.has<flecs::Parent>());
    auto check = [&](float expected) {
        scene.UpdateTransforms();
        CHECK(d.get<WorldTransformComponent>().matrix[3].x == expected);
        CHECK(c.get<TransformComponent>().translation.x == 2.f);
    };
    check(6);
    CHECK(scene.SetParent(c, b));
    check(15);
    REQUIRE(scene.DestroyEntity(a));
    check(15);
    REQUIRE(scene.SetParent(c, root));
    CHECK_FALSE(c.has<flecs::Parent>());
    check(5);
    REQUIRE(scene.SetParent(c, b));
    CHECK(c.has<flecs::Parent>());
    check(15);
    REQUIRE(scene.DestroyEntity(b));
    CHECK_FALSE(d.is_alive());
    CHECK_FALSE(c.is_alive());
    CHECK_FALSE(scene.DestroyEntity(b));
    CHECK(ordinary.is_alive());
}

TEST_CASE("Hierarchy edits reject invalid paths without changing existing links", "[scene]")
{
    Scene s, other;
    auto  root  = s.GetRootEntity();
    auto  a     = s.CreateEntity();
    auto  b     = s.CreateEntity(a);
    auto  stale = s.CreateEntity();
    REQUIRE(s.DestroyEntity(stale));
    auto ordinary = s.GetWorld().entity();
    CHECK_FALSE(s.SetParent(a, b));
    CHECK_FALSE(s.SetParent(root, a));
    CHECK_FALSE(s.DestroyEntity(root));
    CHECK_FALSE(s.DestroyEntity(other.GetRootEntity()));
    CHECK_FALSE(s.DestroyEntity(ordinary));
    for(auto invalid : {flecs::entity{}, stale, other.GetRootEntity(), ordinary})
    {
        CHECK_FALSE(s.CreateEntity(invalid));
        CHECK_FALSE(s.SetParent(a, invalid));
    }
    CHECK_FALSE(s.SetParent(a, a));
    CHECK(s.SetParent(a, root));
    CHECK(a.parent() == root);
    CHECK(b.parent() == a);
    a.set(TransformComponent{.rotation = math::angleAxis(math::radians(90.f), math::vec3(0, 0, 1)), .scale = {2, 1, 1}});
    b.get_mut<TransformComponent>().translation.x = 3.f;
    s.UpdateTransforms();
    CHECK(math::length(math::vec3(b.get<WorldTransformComponent>().matrix[3]) - math::vec3(0, 6, 0)) < 1e-5f);
}
