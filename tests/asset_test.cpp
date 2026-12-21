#include <array>
#include <cstring>

#include "asset_test_files.h"
#include "asset/gltf_importer.h"
#include "math/math.h"
#include "scene/scene_components.h"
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
        CHECK(data.GetWorld().count<scene::TransformComponent>() == 6);
        CHECK(data.GetWorld().count<scene::StaticMeshComponent>() == 2);
        REQUIRE(data.GetResourceStorage().GetTextureCount() == 2);
        REQUIRE(data.GetResourceStorage().GetSamplerCount() == 2);
        CHECK(data.GetResourceStorage().GetTexture({0})->pixels == expectedPixels);
        CHECK(data.GetResourceStorage().GetTexture({1})->pixels == expectedPixels);
        CHECK(data.GetResourceStorage().GetTexture({0})->colorSpace == scene::TextureColorSpace::SRGB);
        CHECK(data.GetResourceStorage().GetTexture({1})->colorSpace == scene::TextureColorSpace::Linear);
        const scene::SamplerData nearestClampMirrored{
            .magFilter  = scene::TextureFilter::Nearest,
            .minFilter  = scene::TextureFilter::Nearest,
            .mipmapMode = scene::TextureMipmapMode::None,
            .wrapU      = scene::TextureWrapMode::ClampToEdge,
            .wrapV      = scene::TextureWrapMode::MirroredRepeat,
        };
        CHECK(*data.GetResourceStorage().GetSampler({0}) == scene::SamplerData{});
        CHECK(*data.GetResourceStorage().GetSampler({1}) == nearestClampMirrored);
        REQUIRE(data.GetResourceStorage().GetMaterialCount() == 2);
        const auto& storage = data.GetResourceStorage();
        REQUIRE(storage.GetMeshCount() == 2);
        REQUIRE(storage.GetGeometryCount() == 1);
        const auto* geometry = storage.GetGeometry({0});
        REQUIRE(geometry);
        REQUIRE(geometry->positions.size() == 6);
        REQUIRE(geometry->normals.size() == 6);
        REQUIRE(geometry->texCoords.size() == 6);
        CHECK(geometry->colors.empty());
        CHECK(geometry->indices == std::vector<uint32_t>{0, 1, 2, 0, 1, 2});
        CHECK(geometry->texCoords[1].x == 1.f);
        CHECK(geometry->normals[0] == math::vec3(0, 0, 1));
        unsigned seen = 0;
        data.GetWorld().each([&](const scene::StaticMeshComponent& binding) {
            const auto* mesh     = storage.GetMesh(binding.mesh);
            const auto* material = storage.GetMaterial(binding.material);
            REQUIRE(mesh);
            REQUIRE(material);
            CHECK(mesh->geometry.index == 0);
            CHECK(mesh->indexCount == 3);
            CHECK(mesh->vertexOffset == int32_t(mesh->firstIndex));
            CHECK(mesh->firstIndex == (material->name == "Blue" ? 0 : 3));
            CHECK(material->baseColorTexture.index == 0);
            CHECK(material->baseColorSampler.index == (material->name == "Blue" ? 0u : 1u));
            if(material->name == "Blue")
            {
                CHECK(material->metallicRoughnessTexture.index == 1);
                CHECK(material->metallicRoughnessSampler.index == 1);
            }
            seen |= material->name == "Blue" ? 1u : (material->name == "Red" ? 2u : 0u);
        });
        CHECK(seen == 3);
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
    auto query = s->GetWorld().query<const scene::WorldTransformComponent, const scene::StaticMeshComponent>();
    auto a     = asset::ImportGLTF(*s, "models/pair.gltf", {0});
    REQUIRE(a);
    CHECK(space.count() == 9);
    CHECK(query.count() == 4);
    auto b = s->CloneEntity(a);
    REQUIRE(b);
    a.get_mut<scene::TransformComponent>().translation.x = 10;
    s->UpdateTransforms();
    CHECK(space.count() == 17);
    CHECK(query.count() == 8);
    CHECK(s->GetResourceStorage().GetMeshCount() == 2);
    CHECK(s->GetResourceStorage().GetGeometryCount() == 1);
    int translated = 0, original = 0, other = 0, movedOther = 0;
    query.each([&](const scene::WorldTransformComponent& world, const scene::StaticMeshComponent& mesh) {
        CHECK(mesh.mesh.index < 2);
        auto t = math::vec3(world.matrix[3]);
        translated += t == math::vec3(13, 2, 0);
        original += t == math::vec3(3, 2, 0);
        other += t == math::vec3(0);
        movedOther += t == math::vec3(10, 0, 0);
    });
    CHECK(translated == 2);
    CHECK(original == 2);
    CHECK(other == 2);
    CHECK(movedOther == 2);
    REQUIRE(s->DestroyEntity(a));
    CHECK(space.count() == 9);
    CHECK(query.count() == 4);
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
    CHECK(data.GetResourceStorage().GetMeshCount() == 2);
    CHECK(data.GetResourceStorage().GetTextureCount() == 2);
    CHECK(data.GetResourceStorage().GetSamplerCount() == 2);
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
    const auto* g = data.GetResourceStorage().GetGeometry({0});
    REQUIRE(g);
    REQUIRE(g->positions.size() == 3);
    REQUIRE(g->normals.size() == 3);
    CHECK(g->tangents.empty());
    CHECK(g->texCoords.empty());
    CHECK(g->colors.empty());
    CHECK(g->normals[0] == math::vec3(0, 0, 1));
    CHECK(g->positions[2] == math::vec3(0, 1, 0));
    CHECK(data.GetWorld().count<scene::TransformComponent>() == 3);
    data.GetWorld().each([](flecs::entity e, const scene::StaticMeshComponent& binding) {
        CHECK_FALSE(binding.material.IsValid());
        CHECK(scene::CalcTRSMatrix(e.get<scene::TransformComponent>()) * math::vec4(1, 0, 0, 1) == math::vec4(1, 0, 0, 1));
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
        const auto& storage = world.GetResourceStorage();
        REQUIRE(storage.GetMeshCount() == 4);
        REQUIRE(storage.GetGeometryCount() == 2);
        REQUIRE(storage.GetMaterialCount() == 4);
        const scene::MaterialData* m     = nullptr;
        unsigned                   added = 0;
        world.GetWorld().each([&](const scene::StaticMeshComponent& binding) {
            const auto* mesh = storage.GetMesh(binding.mesh);
            REQUIRE(mesh);
            auto material = storage.GetMaterial(binding.material);
            REQUIRE(material);
            CHECK(mesh->geometry.index == binding.mesh.index / 2);
            CHECK(material->baseColorTexture.index == 2 * mesh->geometry.index);
            if(mesh->geometry.index == 1)
            {
                ++added;
                if(material->name == "Blue")
                    m = material;
            }
        });
        REQUIRE(added == 2);
        REQUIRE(m);
        CHECK(m->baseColorFactor == math::vec4(.5f, .25f, 0, 1));
        CHECK(m->baseColorTexture.index == 2);
        REQUIRE(world.GetResourceStorage().GetTextureCount() == 4);
        CHECK(world.GetResourceStorage().GetSamplerCount() == 4);
        CHECK_FALSE(world.GetResourceStorage().GetTexture({2})->pixels.empty());
    }
    SECTION("missing metallic roughness image still fails when base color maps are omitted")
    {
        replace(R"("baseColorTexture":{"index":1})", R"("baseColorFactor":[1,1,1,1])");
        replace(R"("baseColorTexture":{"index":0})", R"("baseColorFactor":[1,1,1,1])");
        files.bytes.erase("models/grid a.png");
        CHECK_FALSE(asset::ImportGLTF(world, "models/pair.gltf"));
        CHECK(world.GetResourceStorage().GetTextureCount() == 2);
        CHECK(world.GetResourceStorage().GetSamplerCount() == 2);
    }
    SECTION("failed imports leave existing resource addresses intact")
    {
        SECTION("unsupported second primitive")
        {
            replace(R"("material":0})", R"("material":0,"mode":1})");
        }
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
        const auto* geometry = world.GetResourceStorage().GetGeometry({0});
        const auto* texture  = world.GetResourceStorage().GetTexture({0});
        const auto* material = world.GetResourceStorage().GetMaterial({0});
        const auto* mesh     = world.GetResourceStorage().GetMesh({0});
        CHECK_FALSE(asset::ImportGLTF(world, "models/pair.gltf"));
        CHECK(geometry == world.GetResourceStorage().GetGeometry({0}));
        CHECK(world.GetResourceStorage().GetGeometryCount() == 1);
        CHECK(original.parent() == world.GetRootEntity());
        CHECK(texture == world.GetResourceStorage().GetTexture({0}));
        CHECK(material == world.GetResourceStorage().GetMaterial({0}));
        CHECK(mesh == world.GetResourceStorage().GetMesh({0}));
        CHECK(original.is_alive());
        CHECK(world.GetWorld().count<scene::TransformComponent>() == 6);
        CHECK(world.GetResourceStorage().GetMeshCount() == 2);
        CHECK(world.GetResourceStorage().GetMaterialCount() == 2);
        CHECK(world.GetResourceStorage().GetTextureCount() == 2);
        CHECK(world.GetResourceStorage().GetSamplerCount() == 2);
    }
}

TEST_CASE("glTF imports all core texture slots and shares linear ORM image data", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();
    auto&             bytes = files.bytes.at("models/pair.gltf");
    std::string       json(bytes.begin(), bytes.end());
    const std::string marker = R"("name":"Blue",)";
    const auto        at     = json.find(marker);
    REQUIRE(at != std::string::npos);
    json.insert(at + marker.size(),
                R"("normalTexture":{"index":0,"scale":0.8},"occlusionTexture":{"index":0,"strength":0.4},"emissiveTexture":{"index":0},"emissiveFactor":[0.2,0.3,0.4],)");
    bytes.assign(json.begin(), json.end());
    scene::Scene world;
    REQUIRE(asset::ImportGLTF(world, "models/pair.gltf"));
    const auto& storage = world.GetResourceStorage();
    REQUIRE(storage.GetTextureCount() == 2);
    REQUIRE(storage.GetSamplerCount() == 2);
    const auto* blue = storage.GetMaterial({0});
    const auto* red  = storage.GetMaterial({1});
    REQUIRE(blue);
    REQUIRE(red);
    REQUIRE(blue->name == "Blue");
    CHECK(blue->baseColorTexture == blue->emissiveTexture);
    CHECK(blue->baseColorSampler != blue->emissiveSampler);
    CHECK(blue->emissiveSampler == red->baseColorSampler);
    CHECK(blue->normalTexture == blue->occlusionTexture);
    CHECK(blue->occlusionTexture == blue->metallicRoughnessTexture);
    CHECK(blue->baseColorTexture != blue->normalTexture);
    CHECK(blue->normalScale == 0.8F);
    CHECK(blue->occlusionStrength == 0.4F);
    CHECK(blue->emissiveFactor == math::vec3(0.2F, 0.3F, 0.4F));
    auto missingUV = json;
    for(size_t pos = 0; (pos = missingUV.find(R"(,"TEXCOORD_0":1)", pos)) != std::string::npos;)
        missingUV.erase(pos, std::string_view(R"(,"TEXCOORD_0":1)").size());
    bytes.assign(missingUV.begin(), missingUV.end());
    CHECK_FALSE(asset::ImportGLTF(world, "models/pair.gltf"));
    CHECK(storage.GetMaterial({0}) == blue);
    CHECK(storage.GetTextureCount() == 2);
}

TEST_CASE("glTF rebuilds a primitive with a tangent parallel to its normal", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();
    const std::string json = R"({
      "asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2,"TANGENT":3},"material":0}]}],
      "materials":[{"normalTexture":{"index":0}}],"textures":[{"source":0}],
      "images":[{"uri":"grid%20a.png"}],
      "buffers":[{"uri":"parallel.bin","byteLength":144}],
      "bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},
                     {"buffer":0,"byteOffset":72,"byteLength":24},{"buffer":0,"byteOffset":96,"byteLength":48}],
      "accessors":[
          {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[0,1,1]},
          {"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},
          {"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},
          {"bufferView":3,"componentType":5126,"count":3,"type":"VEC4"}]
    })";
    // The source tangents at the first two corners reproduce Sponza's parallel frame.
    std::array<float, 36> source{0, 0, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 0,
                                 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 1};
    bool                  shouldImport = true;
    SECTION("regenerate the whole primitive") {}
    SECTION("preserve valid source tangents")
    {
        source[25] = source[29] = 1.F;
        source[24] = source[28] = 0.F;
    }
    SECTION("invalid handedness remains an error")
    {
        source[35]   = 0.F;
        shouldImport = false;
    }
    files.bytes["models/parallel.gltf"] = {json.begin(), json.end()};
    auto& binary                        = files.bytes["models/parallel.bin"];
    binary.resize(sizeof(source));
    std::memcpy(binary.data(), source.data(), binary.size());

    scene::Scene world;
    const auto   root = asset::ImportGLTF(world, "models/parallel.gltf");
    REQUIRE(bool(root) == shouldImport);
    const auto& storage = world.GetResourceStorage();
    if(!shouldImport)
    {
        CHECK(storage.GetGeometryCount() == 0);
        CHECK(storage.GetTextureCount() == 0);
        return;
    }
    const auto* geometry = storage.GetGeometry({0});
    REQUIRE(geometry);
    REQUIRE(geometry->positions.size() == 3);
    REQUIRE(geometry->normals.size() == 3);
    REQUIRE(geometry->tangents.size() == 3);
    CHECK(geometry->indices == std::vector<uint32_t>{0, 1, 2});
    REQUIRE(storage.GetMaterial({0}));
    CHECK(storage.GetMaterial({0})->normalTexture.IsValid());
    for(size_t i = 0; i < geometry->positions.size(); ++i)
        CHECK(math::dot(geometry->normals[i], math::vec3(geometry->tangents[i])) == 0.F);
    CHECK(geometry->tangents[0] == math::vec4(0, 1, 0, 1));
    CHECK(geometry->tangents[1] == math::vec4(0, 1, 0, 1));
    CHECK(geometry->tangents[2] == (source[24] == 0.F ? math::vec4(0, 0, 1, 1) : math::vec4(0, 1, 0, 1)));
}

TEST_CASE("glTF samplers map to SamplerData without duplicating TextureData", "[asset]")
{
    Files            files;
    ScopedFileSystem scope(&files);
    files.AddPair();

    // Two materials sharing the same image:
    // - tex 0: omitted sampler -> invalid SamplerID (default sampler)
    // - tex 1: NEAREST + CLAMP_TO_EDGE + MIRRORED_REPEAT (mipmapMode = None)
    // - tex 2: same glTF sampler as tex 1 -> shares SamplerID
    const std::string json              = R"({
      "asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
      "meshes":[{"primitives":[
        {"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":0},
        {"attributes":{"POSITION":0,"TEXCOORD_0":1},"indices":2,"material":1}
      ]}],
      "materials":[
        {"name":"DefaultMat","pbrMetallicRoughness":{"baseColorTexture":{"index":0}}},
        {"name":"NearestMat","pbrMetallicRoughness":{"baseColorTexture":{"index":1}},"emissiveTexture":{"index":2}}
      ],
      "samplers":[
        {"magFilter":9728,"minFilter":9728,"wrapS":33071,"wrapT":33648}
      ],
      "textures":[
        {"source":0},
        {"source":0,"sampler":0},
        {"source":0,"sampler":0}
      ],
      "images":[{"uri":"grid%20a.png"}],
      "buffers":[{"uri":"tri.bin","byteLength":52}],
      "bufferViews":[
        {"buffer":0,"byteLength":48,"byteStride":16,"target":34962},
        {"buffer":0,"byteOffset":48,"byteLength":3,"target":34963}
      ],
      "accessors":[
        {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
        {"bufferView":0,"byteOffset":12,"componentType":5123,"normalized":true,"type":"VEC2","count":3},
        {"bufferView":1,"componentType":5121,"count":3,"type":"SCALAR"}
      ]
    })";
    files.bytes["models/samplers.gltf"] = {json.begin(), json.end()};

    scene::Scene world;
    REQUIRE(asset::ImportGLTF(world, "models/samplers.gltf"));
    const auto& storage = world.GetResourceStorage();
    REQUIRE(storage.GetTextureCount() == 1);
    REQUIRE(storage.GetSamplerCount() == 1);

    const auto* mat0 = storage.GetMaterial({0});
    const auto* mat1 = storage.GetMaterial({1});
    REQUIRE(mat0);
    REQUIRE(mat1);
    CHECK(mat0->baseColorTexture == mat1->baseColorTexture);
    CHECK(mat1->baseColorTexture == mat1->emissiveTexture);
    CHECK_FALSE(mat0->baseColorSampler.IsValid());
    CHECK(mat1->baseColorSampler.IsValid());
    CHECK(mat1->baseColorSampler == mat1->emissiveSampler);

    const auto* nearestSampler = storage.GetSampler(mat1->baseColorSampler);
    REQUIRE(nearestSampler);
    CHECK(*nearestSampler
          == scene::SamplerData{
              .magFilter  = scene::TextureFilter::Nearest,
              .minFilter  = scene::TextureFilter::Nearest,
              .mipmapMode = scene::TextureMipmapMode::None,
              .wrapU      = scene::TextureWrapMode::ClampToEdge,
              .wrapV      = scene::TextureWrapMode::MirroredRepeat,
          });

    // Invalid glTF sampler enum rejects import without mutating existing Scene.
    std::string badJson = json;
    const auto  pos     = badJson.find("9728");
    REQUIRE(pos != std::string::npos);
    badJson.replace(pos, 4, "1234");
    files.bytes["models/bad_sampler.gltf"] = {badJson.begin(), badJson.end()};
    CHECK_FALSE(asset::ImportGLTF(world, "models/bad_sampler.gltf"));
    CHECK(storage.GetTextureCount() == 1);
    CHECK(storage.GetSamplerCount() == 1);
}
