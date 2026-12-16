#include <catch2/catch_test_macros.hpp>

#include "scene/scene_system.h"

using namespace spark::scene;

namespace {
MeshData Triangle()
{
    return {"tri", std::vector<Vertex>(3), {0, 1, 2}, {}};
}
}  // namespace

TEST_CASE("One registered prefab creates independent trees across worlds", "[scene]")
{
    SceneSystem system, other;
    auto*       a       = system.CreateScene();
    auto*       b       = system.CreateScene();
    auto*       foreign = other.CreateScene();
    REQUIRE(system.GetMeshStorage().AddMesh(Triangle()).index == 0);
    flecs::entity one, two;
    {
        Prefab prefab;
        CHECK_FALSE(a->Instantiate(prefab));
        PrefabData data{{Triangle()}, {{.mesh = 0}, {.parent = 0, .mesh = 0}}};
        REQUIRE(system.RegisterPrefab(std::move(data), prefab));
        CHECK(prefab.GetMeshes()[0].index == 1);
        CHECK_FALSE(foreign->Instantiate(prefab));
        CHECK_FALSE(a->Instantiate(prefab, b->GetRoot()));
        one = a->Instantiate(prefab);
        two = b->Instantiate(prefab);
    }
    REQUIRE(one);
    REQUIRE(two);
    one.get_mut<TransformComponent>().translation.x = 4;
    a->UpdateTransforms();
    b->UpdateTransforms();
    CHECK(a->GetMeshQuery().count() == 2);
    CHECK(b->GetMeshQuery().count() == 2);
    flecs::entity saved;
    one.children([&](flecs::entity e) { saved = e; });
    REQUIRE(saved);
    CHECK(saved.get<MeshComponent>().mesh.index == 1);
    CHECK(saved.get<WorldTransformComponent>().matrix[3].x == 4);
    REQUIRE(a->SetParent(saved, a->GetRoot()));
    auto movedIn = a->CreateNode(one);
    REQUIRE(a->DestroyNode(one));
    CHECK_FALSE(movedIn.is_alive());
    CHECK(saved.is_alive());
    CHECK(a->GetMeshQuery().count() == 2);
    CHECK_FALSE(other.DestroyScene(a));
    CHECK_FALSE(system.DestroyScene(nullptr));
    CHECK(system.DestroyScene(a));
    CHECK(two.is_alive());
    CHECK(two.get<WorldTransformComponent>().matrix == glm::mat4(1.f));
    CHECK(system.GetMeshStorage().GetMeshCount() == 2);
}

TEST_CASE("Registration validates the complete batch before publishing IDs", "[scene]")
{
    SceneSystem system;
    Prefab      out;
    REQUIRE(system.RegisterPrefab({{Triangle()}, {{.mesh = 0}}}, out));
    auto bad       = Triangle();
    bad.indices[2] = 3;
    CHECK_FALSE(system.RegisterPrefab({{Triangle(), bad}, {}}, out));
    CHECK_FALSE(system.RegisterPrefab({{}, {{.parent = 0}}}, out));
    CHECK_FALSE(system.RegisterPrefab({{}, {{.mesh = 0}}}, out));
    CHECK_FALSE(system.GetMeshStorage().AddMesh({}).IsValid());
    CHECK(system.GetMeshStorage().GetMeshCount() == 1);
    CHECK(out.GetMeshes().size() == 1);
    REQUIRE(system.CreateScene()->Instantiate(out));
}
