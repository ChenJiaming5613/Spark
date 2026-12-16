#include <limits>
#include <catch2/catch_test_macros.hpp>

#include "scene/scene_system.h"

using namespace spark::scene;

namespace {
MeshData Triangle()
{
    return {"tri", std::vector<Vertex>(3), {0, 1, 2}, {}};
}
}  // namespace

TEST_CASE("Active scene and resource ownership are independent", "[scene]")
{
    SceneSystem system, other;
    auto*       a = system.CreateScene();
    auto*       b = system.CreateScene();
    CHECK(system.GetSceneCount() == 2);
    CHECK(system.GetScene(1) == b);
    CHECK_FALSE(system.GetScene(2));
    CHECK(system.GetActiveScene() == a);
    CHECK_FALSE(system.SetActiveScene(other.CreateScene()));
    CHECK_FALSE(other.DestroyScene(a));
    CHECK_FALSE(system.DestroyScene(nullptr));
    CHECK(a->GetMeshStorage().AddMesh(Triangle()).index == 0);
    CHECK(b->GetMeshStorage().GetMeshCount() == 0);
    CHECK(b->GetMeshStorage().AddMesh(Triangle()).index == 0);
    CHECK(system.SetActiveScene(nullptr));
    CHECK_FALSE(system.GetActiveScene());
    CHECK(system.SetActiveScene(b));
    CHECK(system.DestroyScene(b));
    CHECK_FALSE(system.GetActiveScene());
    CHECK(system.GetScene(0) == a);
}
TEST_CASE("Clone snapshots local transforms and shares mesh IDs", "[scene]")
{
    Scene a, b;
    auto  parent = a.CreateEntity();
    auto  root   = a.CreateEntity(parent);
    auto  child  = a.CreateEntity(root);
    auto  leaf   = a.CreateEntity(child);
    leaf.set(MeshComponent{a.GetMeshStorage().AddMesh(Triangle())});
    parent.get_mut<TransformComponent>().translation.x = 10;
    root.get_mut<TransformComponent>().translation.x   = 2;
    child.get_mut<TransformComponent>().translation.x  = 1;
    CHECK_FALSE(a.CloneEntity(a.GetRoot()));
    CHECK_FALSE(b.CloneEntity(root));
    CHECK_FALSE(a.CloneEntity(a.GetWorld().entity()));
    auto shallow = a.CloneEntity(root, false);
    REQUIRE(shallow);
    shallow.children([](flecs::entity) { FAIL("unexpected descendant"); });
    auto copy = a.CloneEntity(root);
    REQUIRE(copy);
    CHECK(copy.parent() == a.GetRoot());
    CHECK(a.DestroyEntity(root));
    CHECK_FALSE(a.CloneEntity(root));
    a.UpdateTransforms();
    auto query = a.GetWorld().query<const MeshComponent>();
    REQUIRE(query.count() == 1);
    query.each([](flecs::entity e, const MeshComponent& c) {
        CHECK(c.mesh.index == 0);
        CHECK(e.get<WorldTransformComponent>().matrix[3].x == 3.f);
    });
    CHECK(a.GetMeshStorage().GetMeshCount() == 1);
}
TEST_CASE("CPU data release preserves slots and metadata", "[scene]")
{
    Scene s;
    auto& textures = s.GetTextureStorage();
    CHECK_FALSE(textures.AddTexture({"bad", UINT32_MAX, UINT32_MAX, {}}).IsValid());
    auto tex = textures.AddTexture({"white", 1, 1, {255, 255, 255, 255}});
    auto mat = s.GetMaterialStorage().AddMaterial({.baseColorTexture = tex});
    auto tri = Triangle();
    tri.materials.push_back(mat);
    auto id        = s.GetMeshStorage().AddMesh(std::move(tri));
    auto bad       = Triangle();
    bad.indices[2] = 3;
    CHECK_FALSE(s.GetMeshStorage().AddMesh(std::move(bad)).IsValid());
    s.ReleaseCpuData();
    s.ReleaseCpuData();
    const auto& mesh = s.GetMeshStorage().GetMesh(id);
    CHECK(mesh.vertexCount == 3);
    CHECK(mesh.indexCount == 3);
    CHECK(mesh.vertices.capacity() == 0);
    CHECK(mesh.indices.capacity() == 0);
    CHECK(mesh.materials.at(0) == mat);
    CHECK(s.GetMaterialStorage().GetMaterial(mat)->baseColorTexture == tex);
    CHECK(textures.GetTexture(tex)->pixels.capacity() == 0);
    CHECK(textures.GetTexture(tex)->width == 1);
}

TEST_CASE("Storage insertion uses the CPU payload validation rules", "[scene]")
{
    Scene scene;
    auto  mesh = Triangle();
    REQUIRE(mesh.IsValid());
    mesh.materials.push_back({});
    mesh.subMeshes.push_back({0, 3, 0, 1});
    CHECK_FALSE(mesh.IsValid());
    CHECK_FALSE(scene.GetMeshStorage().AddMesh(std::move(mesh)).IsValid());

    MaterialData material;
    REQUIRE(material.IsValid());
    material.baseColorFactor.x = std::numeric_limits<float>::infinity();
    CHECK_FALSE(material.IsValid());
    CHECK_FALSE(scene.GetMaterialStorage().AddMaterial(std::move(material)).IsValid());

    TextureData texture{"pixel", 1, 1, {0, 0, 0, 255}};
    REQUIRE(texture.IsValid());
    texture.pixels.pop_back();
    CHECK_FALSE(texture.IsValid());
    CHECK_FALSE(scene.GetTextureStorage().AddTexture(std::move(texture)).IsValid());
}
