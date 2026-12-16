#include "asset_test_files.h"
#include "asset/gltf_importer.h"
#include "scene/scene_system.h"

using namespace spark;
using namespace spark::asset::test;

TEST_CASE("External, data URI and GLB images share one decoded texture", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();
    files.Add("models/inline.gltf");
    files.Add("models/pair.glb");
    for(const char* path : {"models/pair.gltf", "models/inline.gltf", "models/pair.glb"})
    {
        INFO(path);
        scene::Scene data;
        auto         root = asset::ImportGLTF(data, path);
        REQUIRE(root);
        CHECK(data.GetWorld().count<scene::TransformComponent>() == 4);
        CHECK(data.GetWorld().count<scene::MeshComponent>() == 1);
        REQUIRE(data.GetResourceStorage().GetTextureCount() == 1);
        CHECK(data.GetResourceStorage().GetTexture({0})->pixels == expectedPixels);
        REQUIRE(data.GetResourceStorage().GetMaterialCount() == 2);
        REQUIRE(data.GetResourceStorage().GetMeshCount() == 1);
        const auto* mesh = data.GetResourceStorage().GetMesh({0});
        REQUIRE(mesh);
        REQUIRE(mesh->materials.size() == 2);
        CHECK(data.GetResourceStorage().GetMaterial(mesh->materials[0])->name == "Blue");
        CHECK(data.GetResourceStorage().GetMaterial(mesh->materials[1])->name == "Red");
        for(auto id : mesh->materials)
            CHECK(data.GetResourceStorage().GetMaterial(id)->baseColorTexture.index == 0);
        REQUIRE(mesh->vertices.size() == 6);
        REQUIRE(mesh->subMeshes.size() == 2);
        CHECK(mesh->subMeshes[1].firstIndex == 3);
        CHECK(mesh->subMeshes[1].vertexOffset == 3);
        CHECK(mesh->indices == std::vector<uint32_t>{0, 1, 2, 0, 1, 2});
        CHECK(mesh->vertices[1].texCoord.x == 1.f);
        CHECK(mesh->vertices[0].normal == glm::vec3(0, 0, 1));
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
    auto query           = s->GetWorld().query<const scene::WorldTransformComponent, const scene::MeshComponent>();
    auto a               = asset::ImportGLTF(*s, "models/pair.gltf", {0});
    REQUIRE(a);
    CHECK(space.count() == 5);
    CHECK(query.count() == 2);
    auto b = s->CloneEntity(a);
    REQUIRE(b);
    a.get_mut<scene::TransformComponent>().translation.x = 10;
    s->UpdateTransforms();
    CHECK(space.count() == 9);
    CHECK(query.count() == 4);
    CHECK(s->GetResourceStorage().GetMeshCount() == 1);
    bool translated = false, original = false;
    query.each([&](const scene::WorldTransformComponent& world, const scene::MeshComponent& mesh) {
        CHECK(mesh.mesh.index == 0);
        translated |= glm::vec3(world.matrix[3]) == glm::vec3(13, 2, 0);
        original |= glm::vec3(world.matrix[3]) == glm::vec3(3, 2, 0);
    });
    CHECK(translated);
    CHECK(original);
    REQUIRE(s->DestroyEntity(a));
    CHECK(space.count() == 5);
    CHECK(query.count() == 2);
    REQUIRE(s->DestroyEntity(b));
    CHECK(space.count() == 1);
    CHECK(query.count() == 0);
}

TEST_CASE("Import errors preserve existing output", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();
    files.Add("models/bad-index.gltf");
    files.Add("models/bad.bin");
    files.Add("models/cycle.gltf");
    scene::Scene data;
    auto         sentinel = asset::ImportGLTF(data, "models/pair.gltf");
    REQUIRE(sentinel);
    CHECK_FALSE(asset::ImportGLTF(data, "models/pair.gltf", {9}));
    CHECK_FALSE(asset::ImportGLTF(data, "models/bad-index.gltf"));
    CHECK_FALSE(asset::ImportGLTF(data, "models/cycle.gltf"));
    files.bytes.erase("models/tri.bin");
    CHECK_FALSE(asset::ImportGLTF(data, "models/pair.gltf"));
    CHECK(sentinel.is_alive());
    CHECK(data.GetResourceStorage().GetMeshCount() == 1);
    CHECK(data.GetResourceStorage().GetTextureCount() == 1);
    CHECK(data.GetResourceStorage().GetMaterialCount() == 2);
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
    scene::Scene data;
    REQUIRE(asset::ImportGLTF(data, "a.gltf"));
    REQUIRE(data.GetResourceStorage().GetMeshCount() == 1);
    const auto& v = data.GetResourceStorage().GetMesh({0})->vertices;
    REQUIRE(v.size() == 3);
    CHECK(v[0].normal == glm::vec3(0, 0, 1));
    CHECK(v[2].position == glm::vec3(0, 1, 0));
    data.GetWorld().each([](flecs::entity e, const scene::MeshComponent&) {
        CHECK(e.get<scene::TransformComponent>().ToMatrix() * glm::vec4(1, 0, 0, 1) == glm::vec4(1, 0, 0, 1));
    });
    bytes[49] = 1;
    CHECK_FALSE(asset::ImportGLTF(data, "a.gltf"));
    bytes.resize(75);
    CHECK_FALSE(asset::ImportGLTF(data, "a.gltf"));
}

TEST_CASE("Multiple imports remap resources and keep existing entities on failure", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();
    files.Add("models/rgb.jpg");
    scene::Scene world;
    auto         original = asset::ImportGLTF(world, "models/pair.gltf");
    REQUIRE(original);
    auto&       src = files.bytes["models/pair.gltf"];
    std::string json(src.begin(), src.end());
    auto        replace = [&](const std::string& from, const std::string& to) {
        auto pos = json.find(from);
        REQUIRE(pos != std::string::npos);
        json.replace(pos, from.size(), to);
        src.assign(json.begin(), json.end());
    };
    SECTION("jpeg and material factors")
    {
        replace("grid%20a.png", "rgb.jpg");
        replace(R"("baseColorTexture":{"index":1})", R"("baseColorFactor":[0.5,0.25,0,1],"baseColorTexture":{"index":1})");
        REQUIRE(asset::ImportGLTF(world, "models/pair.gltf"));
        CHECK(world.GetResourceStorage().GetMeshCount() == 2);
        const auto* mesh = world.GetResourceStorage().GetMesh({1});
        REQUIRE(mesh);
        auto m = world.GetResourceStorage().GetMaterial(mesh->materials.at(0));
        REQUIRE(m);
        CHECK(m->baseColorFactor == glm::vec4(.5f, .25f, 0, 1));
        CHECK(m->baseColorTexture.index == 1);
        REQUIRE(world.GetResourceStorage().GetTextureCount() == 2);
        CHECK_FALSE(world.GetResourceStorage().GetTexture({1})->pixels.empty());
    }
    SECTION("unused metallic channel does not open missing image")
    {
        replace(R"("baseColorTexture":{"index":1})", R"("baseColorFactor":[1,1,1,1])");
        replace(R"("baseColorTexture":{"index":0})", R"("baseColorFactor":[1,1,1,1])");
        files.bytes.erase("models/grid a.png");
        REQUIRE(asset::ImportGLTF(world, "models/pair.gltf"));
        CHECK(world.GetResourceStorage().GetTextureCount() == 1);
    }
    SECTION("failed imports leave existing resource addresses intact")
    {
        SECTION("missing image")
        {
            files.bytes.erase("models/grid a.png");
        }
        SECTION("corrupt image")
        {
            files.bytes["models/grid a.png"] = {1, 2, 3};
        }
        SECTION("unsupported UV set")
        {
            replace(R"("baseColorTexture":{"index":0})", R"("baseColorTexture":{"index":0,"texCoord":1})");
        }
        SECTION("non-finite factor in the second material after decoding the shared texture")
        {
            replace(R"("baseColorTexture":{"index":0})", R"("baseColorFactor":[1e100,1,1,1],"baseColorTexture":{"index":0})");
        }
        SECTION("bad image index")
        {
            replace(R"("source":0)", R"("source":42)");
        }
        // Rolling back counts after growing a storage would still invalidate these borrows.
        const auto* texture  = world.GetResourceStorage().GetTexture({0});
        const auto* material = world.GetResourceStorage().GetMaterial({0});
        const auto* mesh     = world.GetResourceStorage().GetMesh({0});
        CHECK_FALSE(asset::ImportGLTF(world, "models/pair.gltf"));
        CHECK(texture == world.GetResourceStorage().GetTexture({0}));
        CHECK(material == world.GetResourceStorage().GetMaterial({0}));
        CHECK(mesh == world.GetResourceStorage().GetMesh({0}));
        CHECK(original.is_alive());
        CHECK(world.GetWorld().count<scene::TransformComponent>() == 4);
        CHECK(world.GetResourceStorage().GetMeshCount() == 1);
        CHECK(world.GetResourceStorage().GetMaterialCount() == 2);
        CHECK(world.GetResourceStorage().GetTextureCount() == 1);
    }
}
