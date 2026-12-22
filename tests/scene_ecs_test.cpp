#include <limits>
#include <catch2/catch_test_macros.hpp>

#include "math/math.h"
#include "scene/scene_system.h"

using namespace spark;
using namespace spark::scene;

namespace {
GeometryData Triangle()
{
    return {.name = "tri", .positions = std::vector<math::vec3>(3), .indices = {0, 1, 2}};
}

MeshID AddTriangle(ResourceStorage& storage)
{
    return storage.AddMesh({"tri", storage.AddGeometry(Triangle()), 0, 3});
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
    CHECK(AddTriangle(a->GetResourceStorage()).index == 0);
    CHECK(b->GetResourceStorage().GetMeshCount() == 0);
    CHECK(AddTriangle(b->GetResourceStorage()).index == 0);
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
    auto  parent  = a.CreateEntity();
    auto  root    = a.CreateEntity(parent);
    auto  child   = a.CreateEntity(root);
    auto  leaf    = a.CreateEntity(child);
    auto& storage = a.GetResourceStorage();
    leaf.set(StaticMeshComponent{AddTriangle(storage), storage.AddMaterial({})});
    auto single = a.CloneEntity(leaf, false);
    REQUIRE(single);
    CHECK(single.get<StaticMeshComponent>().material.index == 0);
    single.set(StaticMeshComponent{{0}, storage.AddMaterial({})});
    CHECK(leaf.get<StaticMeshComponent>().material.index == 0);
    REQUIRE(a.DestroyEntity(single));
    parent.get_mut<TransformComponent>().translation.x = 10;
    root.get_mut<TransformComponent>().translation.x   = 2;
    child.get_mut<TransformComponent>().translation.x  = 1;
    CHECK_FALSE(a.CloneEntity(a.GetRootEntity()));
    CHECK_FALSE(b.CloneEntity(root));
    CHECK_FALSE(a.CloneEntity(a.GetWorld().entity()));
    auto shallow = a.CloneEntity(root, false);
    REQUIRE(shallow);
    shallow.children([](flecs::entity) { FAIL("unexpected descendant"); });
    auto copy = a.CloneEntity(root);
    REQUIRE(copy);
    CHECK(copy.parent() == a.GetRootEntity());
    CHECK(a.DestroyEntity(root));
    CHECK_FALSE(a.CloneEntity(root));
    a.UpdateTransforms();
    auto query = a.GetWorld().query<const StaticMeshComponent>();
    REQUIRE(query.count() == 1);
    query.each([](flecs::entity e, const StaticMeshComponent& c) {
        CHECK(c.mesh.index == 0);
        CHECK(c.material.index == 0);
        CHECK(e.get<WorldTransformComponent>().matrix[3].x == 3.f);
    });
    CHECK(a.GetResourceStorage().GetMeshCount() == 1);
}
TEST_CASE("CPU data release preserves geometry ranges and metadata", "[scene]")
{
    Scene s;
    auto& storage = s.GetResourceStorage();
    CHECK_FALSE(storage.AddTexture({"bad", UINT32_MAX, UINT32_MAX, {}}).IsValid());
    auto tex = storage.AddTexture({"white", 1, 1, {255, 255, 255, 255}});
    auto mat = storage.AddMaterial({.baseColorTexture = tex});
    auto id  = AddTriangle(storage);
    s.ReleaseCpuData();
    s.ReleaseCpuData();
    const auto* mesh = storage.GetMesh(id);
    REQUIRE(mesh);
    CHECK(mesh->indexCount == 3);
    const auto* geometry = storage.GetGeometry(mesh->geometry);
    REQUIRE(geometry);
    CHECK(geometry->vertexCount == 3);
    CHECK(geometry->indexCount == 3);
    CHECK(geometry->positions.capacity() == 0);
    CHECK(geometry->normals.capacity() == 0);
    CHECK(geometry->tangents.capacity() == 0);
    CHECK(geometry->texCoords.capacity() == 0);
    CHECK(geometry->colors.capacity() == 0);
    CHECK(geometry->indices.capacity() == 0);
    CHECK_FALSE(storage.AddMesh({"released", mesh->geometry, 0, 3}).IsValid());
    CHECK(storage.GetMaterial(mat)->baseColorTexture == tex);
    CHECK(storage.GetTexture(tex)->pixels.capacity() == 0);
    CHECK(storage.GetTexture(tex)->width == 1);
}

TEST_CASE("Storage insertion uses the CPU payload validation rules", "[scene]")
{
    Scene scene;
    auto  mesh = Triangle();
    REQUIRE(mesh.IsValid());
    mesh.positions.front().x = std::numeric_limits<float>::infinity();
    CHECK_FALSE(mesh.IsValid());
    CHECK_FALSE(scene.GetResourceStorage().AddGeometry(std::move(mesh)).IsValid());

    auto mismatched = Triangle();
    mismatched.colors.resize(2);
    CHECK_FALSE(mismatched.IsValid());
    CHECK_FALSE(scene.GetResourceStorage().AddGeometry(std::move(mismatched)).IsValid());

    MaterialData material;
    REQUIRE(material.IsValid());
    material.baseColorFactor.x = std::numeric_limits<float>::infinity();
    CHECK_FALSE(material.IsValid());
    CHECK_FALSE(scene.GetResourceStorage().AddMaterial(std::move(material)).IsValid());

    TextureData texture{"pixel", 1, 1, {0, 0, 0, 255}};
    REQUIRE(texture.IsValid());
    texture.pixels.pop_back();
    CHECK_FALSE(texture.IsValid());
    CHECK_FALSE(scene.GetResourceStorage().AddTexture(std::move(texture)).IsValid());
}

TEST_CASE("ResourceStorage accepts only existing dependencies or omitted references", "[scene]")
{
    Scene        scene;
    auto&        storage = scene.GetResourceStorage();
    const Scene& view    = scene;
    const auto&  read    = view.GetResourceStorage();
    CHECK_FALSE(read.GetMesh({}));
    CHECK_FALSE(read.GetMaterial({}));
    CHECK_FALSE(read.GetTexture({}));
    CHECK_FALSE(read.GetMesh({0}));
    CHECK_FALSE(read.GetMaterial({0}));
    CHECK_FALSE(read.GetTexture({0}));

    MaterialData material{.baseColorTexture = {0}};
    CHECK_FALSE(read.GetGeometry({}));
    CHECK_FALSE(read.GetGeometry({0}));
    MeshData mesh{"absent", {0}, 0, 3};
    CHECK_FALSE(storage.AddMaterial(std::move(material)).IsValid());
    CHECK_FALSE(storage.AddMesh(std::move(mesh)).IsValid());
    CHECK(read.GetMaterialCount() == 0);
    CHECK(read.GetMeshCount() == 0);

    auto texture = storage.AddTexture({"pixel", 1, 1, {255, 255, 255, 255}});
    REQUIRE(texture.index == 0);
    auto mat = storage.AddMaterial({.baseColorTexture = texture});
    REQUIRE(mat.index == 0);
    auto id = AddTriangle(storage);
    REQUIRE(id.index == 0);
    REQUIRE(read.GetMesh(id));
    CHECK(read.GetMesh(id)->geometry.index == 0);
    REQUIRE(read.GetMaterial(mat));
    CHECK(read.GetMaterial(mat)->baseColorTexture == texture);
    CHECK(storage.AddMaterial({}).IsValid());
    CHECK(AddTriangle(storage).IsValid());
}

TEST_CASE("Mesh ranges use signed base vertices and bound only referenced positions", "[scene]")
{
    ResourceStorage storage;
    auto            data = Triangle();
    data.positions.resize(7);
    for(size_t i = 0; i < data.positions.size(); ++i)
        data.positions[i] = math::vec3(float(i + 1), -float(i + 1), 2.f);
    data.indices = {0, 1, 2, 1, 2, 3, UINT32_MAX};
    auto g       = storage.AddGeometry(std::move(data));
    REQUIRE(g.IsValid());
    auto a = storage.AddMesh({"a", g, 0, 3, 3});
    auto b = storage.AddMesh({"b", g, 3, 3, -1});
    REQUIRE(a.IsValid());
    REQUIRE(b.IsValid());
    storage.ReleaseCpuData();
    CHECK(storage.GetMesh(a)->bounds.min == math::vec3(4, -6, 2));
    CHECK(storage.GetMesh(a)->bounds.max == math::vec3(6, -4, 2));
    CHECK(storage.GetMesh(b)->bounds.min == math::vec3(1, -3, 2));
    CHECK(storage.GetMesh(b)->bounds.max == math::vec3(3, -1, 2));
}

TEST_CASE("Invalid draw ranges never enter the mesh table", "[scene]")
{
    ResourceStorage storage;
    auto            g = storage.AddGeometry(Triangle());
    REQUIRE(g.IsValid());
    for(auto bad : {MeshData{"", g, 0, 3, -1}, MeshData{"", g, 0, 3, 1}, MeshData{"", g, UINT32_MAX, 3},
                    MeshData{"", g, 1, UINT32_MAX}, MeshData{"", g, 0, 0}, MeshData{"", g, 0, 2}, MeshData{"", g, 1, 3}})
    {
        CHECK_FALSE(bad.IsValid(*storage.GetGeometry(g)));
        CHECK_FALSE(storage.AddMesh(std::move(bad)).IsValid());
    }
    auto data           = Triangle();
    data.indices.back() = UINT32_MAX;
    CHECK_FALSE(storage.AddMesh({"", storage.AddGeometry(std::move(data)), 0, 3}).IsValid());
    CHECK(storage.GetMeshCount() == 0);
}

TEST_CASE("Cloning a light preserves its parameters and creates an independent component", "[scene]")
{
    Scene scene;
    auto  parent = scene.CreateEntity();
    auto  light  = scene.CreateEntity(parent);
    light.set(DirectionalLightComponent{{0.2F, 0.4F, 0.8F}, 4.F});
    auto shallow = scene.CloneEntity(light, false);
    REQUIRE(shallow);
    CHECK(shallow.get<DirectionalLightComponent>().intensity == 4.F);
    shallow.get_mut<DirectionalLightComponent>().intensity = 1.F;
    CHECK(light.get<DirectionalLightComponent>().intensity == 4.F);
    auto tree = scene.CloneEntity(parent);
    REQUIRE(tree);
    uint32_t children = 0;
    tree.children([&](flecs::entity child) {
        ++children;
        CHECK(child.get<DirectionalLightComponent>().color == math::vec3(0.2F, 0.4F, 0.8F));
    });
    CHECK(children == 1);
}

TEST_CASE("Scene enforces sibling-unique entity names with automatic numbering", "[scene]")
{
    Scene scene;
    auto  parentA = scene.CreateEntity();
    auto  parentB = scene.CreateEntity();
    REQUIRE(scene.SetEntityName(parentA, "Group"));
    REQUIRE(scene.SetEntityName(parentB, "Group"));
    CHECK(std::string(parentA.name()) == "Group");
    CHECK(std::string(parentB.name()) == "Group_1");

    // Different parents may share identical child names, including names containing dots.
    auto a1 = scene.CreateEntity(parentA);
    auto a2 = scene.CreateEntity(parentA);
    auto a3 = scene.CreateEntity(parentA);
    auto b1 = scene.CreateEntity(parentB);
    REQUIRE(scene.SetEntityName(a1, "Mesh.001"));
    REQUIRE(scene.SetEntityName(a2, "Mesh.001"));
    REQUIRE(scene.SetEntityName(a3, "Mesh.001"));
    REQUIRE(scene.SetEntityName(b1, "Mesh.001"));
    CHECK(std::string(a1.name()) == "Mesh.001");
    CHECK(std::string(a2.name()) == "Mesh.001_1");
    CHECK(std::string(a3.name()) == "Mesh.001_2");
    CHECK(std::string(b1.name()) == "Mesh.001");

    // Reparenting a named entity under a parent that already has the same name auto-numbers it.
    REQUIRE(scene.SetParent(b1, parentA));
    CHECK(std::string(b1.name()) == "Mesh.001_3");

    // Cloning auto-numbers the cloned root under Scene root while preserving unique child names.
    auto cloned = scene.CloneEntity(parentA);
    REQUIRE(cloned);
    CHECK(std::string(cloned.name()) == "Group_2");
    uint32_t matchedChild = 0;
    cloned.children([&](flecs::entity child) {
        if(std::string(child.name()) == "Mesh.001")
            ++matchedChild;
    });
    CHECK(matchedChild == 1U);

    // Clearing name removes it; root cannot be renamed.
    REQUIRE(scene.SetEntityName(a1, ""));
    CHECK(a1.name().size() == 0);
    CHECK_FALSE(scene.SetEntityName(scene.GetRootEntity(), "Root"));
}
