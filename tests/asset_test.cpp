#include "asset_test_files.h"
#include "asset/gltf_importer.h"
#include "scene/scene_system.h"

using namespace spark;
using namespace spark::asset::test;

TEST_CASE("Geometry import supports all buffer sources without opening textures", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.Add("models/pair.gltf");
    files.Add("models/tri.bin");
    files.Add("models/inline.gltf");
    files.Add("models/pair.glb");
    for(const char* path : {"models/pair.gltf", "models/inline.gltf", "models/pair.glb"})
    {
        INFO(path);
        scene::PrefabData data;
        REQUIRE(asset::ImportGLTF(path, data));
        REQUIRE(data.meshes.size() == 1);
        REQUIRE(data.nodes.size() == 2);
        CHECK(data.nodes[0].parent == scene::InvalidIndex);
        CHECK(data.nodes[1].parent == 0);
        CHECK(data.nodes[1].mesh == 0);
        const auto& mesh = data.meshes[0];
        REQUIRE(mesh.vertices.size() == 6);
        REQUIRE(mesh.subMeshes.size() == 2);
        CHECK(mesh.subMeshes[1].firstIndex == 3);
        CHECK(mesh.subMeshes[1].vertexOffset == 3);
        CHECK(mesh.indices == std::vector<uint32_t>{0, 1, 2, 0, 1, 2});
        CHECK(mesh.vertices[1].texCoord.x == 1.f);
        CHECK(mesh.vertices[0].normal == glm::vec3(0, 0, 1));
    }
}

TEST_CASE("A selected multi-root scene shares geometry but not entity lifetimes", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();
    scene::SceneSystem system;
    auto*              s = system.CreateScene();
    auto space           = s->GetWorld().query<const scene::TransformComponent, const scene::WorldTransformComponent>();
    scene::PrefabData data;
    REQUIRE(asset::ImportGLTF("models/pair.gltf", data, {0}));
    REQUIRE(data.nodes.size() == 3);
    scene::Prefab prefab;
    REQUIRE(system.RegisterPrefab(std::move(data), prefab));
    auto a = s->Instantiate(prefab);
    auto b = s->Instantiate(prefab);
    REQUIRE(a);
    REQUIRE(b);
    a.get_mut<scene::TransformComponent>().translation.x = 10;
    s->UpdateTransforms();
    CHECK(space.count() == 9);
    CHECK(s->GetMeshQuery().count() == 4);
    CHECK(system.GetMeshStorage().GetMeshCount() == 1);
    bool translated = false, original = false;
    s->GetMeshQuery().each([&](const scene::WorldTransformComponent& world, const scene::MeshComponent& mesh) {
        CHECK(mesh.mesh.index == 0);
        translated |= glm::vec3(world.matrix[3]) == glm::vec3(13, 2, 0);
        original |= glm::vec3(world.matrix[3]) == glm::vec3(3, 2, 0);
    });
    CHECK(translated);
    CHECK(original);
    REQUIRE(s->DestroyNode(a));
    CHECK(space.count() == 5);
    CHECK(s->GetMeshQuery().count() == 2);
    REQUIRE(s->DestroyNode(b));
    CHECK(space.count() == 1);
    CHECK(s->GetMeshQuery().count() == 0);
}

TEST_CASE("Import errors preserve existing output", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();
    files.Add("models/bad-index.gltf");
    files.Add("models/bad.bin");
    files.Add("models/cycle.gltf");
    scene::PrefabData data;
    data.nodes.push_back({.name = "sentinel"});
    CHECK_FALSE(asset::ImportGLTF("models/pair.gltf", data, {9}));
    CHECK_FALSE(asset::ImportGLTF("models/bad-index.gltf", data));
    CHECK_FALSE(asset::ImportGLTF("models/cycle.gltf", data));
    files.bytes.erase("models/tri.bin");
    CHECK_FALSE(asset::ImportGLTF("models/pair.gltf", data));
    REQUIRE(data.nodes.size() == 1);
    CHECK(data.nodes.front().name == "sentinel");
}

TEST_CASE("Sparse overrides are packed independently of the base stride", "[asset]")
{
    Files             files;
    ScopedFileSystem  scope(&files);
    const std::string json = R"({
      "asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],
      "nodes":[{"mesh":0,"matrix":[-2,0,0,0,0,1,0,0,0,0,1,0,3,0,0,1]}],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
      "buffers":[{"uri":"sparse%20data.bin","byteLength":76}],
      "bufferViews":[{"buffer":0,"byteLength":48,"byteStride":16},
                     {"buffer":0,"byteOffset":48,"byteLength":2},
                     {"buffer":0,"byteOffset":52,"byteLength":24}],
      "accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":3,
        "min":[0,0,0],"max":[1,1,0],"sparse":{"count":2,
        "indices":{"bufferView":1,"componentType":5121},"values":{"bufferView":2}}}]
    })";
    files.bytes["a.gltf"]  = {json.begin(), json.end()};
    auto& bytes            = files.bytes["sparse data.bin"];
    bytes.resize(76);
    bytes[48] = 1;
    bytes[49] = 2;
    bytes[54] = bytes[70] = 0x80;
    bytes[55] = bytes[71] = 0x3f;
    scene::PrefabData data;
    REQUIRE(asset::ImportGLTF("a.gltf", data));
    REQUIRE(data.meshes.size() == 1);
    const auto& v = data.meshes[0].vertices;
    REQUIRE(v.size() == 3);
    CHECK(v[0].normal == glm::vec3(0, 0, 1));
    CHECK(v[2].position == glm::vec3(0, 1, 0));
    CHECK(data.nodes[0].local.ToMatrix() * glm::vec4(1, 0, 0, 1) == glm::vec4(1, 0, 0, 1));
    bytes[49] = 1;
    CHECK_FALSE(asset::ImportGLTF("a.gltf", data));
    bytes.resize(75);
    CHECK_FALSE(asset::ImportGLTF("a.gltf", data));
}
