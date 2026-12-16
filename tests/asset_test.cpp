#include "asset/asset.h"
#include "asset_test_files.h"

#include <array>
#include <string>

using namespace spark;
using namespace spark::asset;
using namespace spark::asset::test;

namespace {

void CheckPair(const Model& model)
{
    REQUIRE(model.meshes.size() == 1);
    const auto& mesh = model.meshes[0];
    CHECK(mesh.name == "Pair");
    REQUIRE(mesh.vertices.size() == 6);
    REQUIRE(mesh.indices.size() == 6);
    CHECK(mesh.indices == std::vector<uint32_t>{0, 1, 2, 3, 4, 5});

    const std::array<glm::vec3, 3> positions{
        glm::vec3{0.0F, 0.0F, 0.0F},
        glm::vec3{1.0F, 0.0F, 0.0F},
        glm::vec3{0.0F, 1.0F, 0.0F},
    };
    for(size_t i = 0; i < 3; ++i)
    {
        CHECK(mesh.vertices[i].position == positions[i]);
        CHECK(mesh.vertices[i + 3].position == positions[i]);
    }
    CHECK(mesh.vertices[0].uv == glm::vec2{0.0F, 0.0F});

    REQUIRE(mesh.primitives.size() == 2);
    CHECK(mesh.primitives[0].firstIndex == 0);
    CHECK(mesh.primitives[0].indexCount == 3);
    CHECK(mesh.primitives[0].material == 1);
    CHECK(mesh.primitives[1].firstIndex == 3);
    CHECK(mesh.primitives[1].indexCount == 3);
    CHECK(mesh.primitives[1].material == 0);

    REQUIRE(model.images.size() == 1);
    CHECK(model.images[0].pixels == expectedPixels);

    REQUIRE(model.samplers.size() == 2);
    CHECK(model.samplers[0].magFilter == Sampler::Filter::Nearest);
    CHECK(model.samplers[0].minFilter == Sampler::Filter::Nearest);
    CHECK(model.samplers[0].wrapS == Sampler::Wrap::ClampToEdge);
    CHECK(model.samplers[0].wrapT == Sampler::Wrap::MirroredRepeat);
    CHECK(model.samplers[1].magFilter == Sampler::Filter::Linear);
    CHECK(model.samplers[1].minFilter == Sampler::Filter::LinearMipmapLinear);
    CHECK(model.samplers[1].wrapS == Sampler::Wrap::Repeat);

    REQUIRE(model.textures.size() == 2);
    CHECK(model.textures[0].image == 0);
    CHECK(model.textures[0].sampler == 0);
    CHECK(model.textures[1].image == 0);
    CHECK(model.textures[1].sampler == 1);

    REQUIRE(model.materials.size() == 2);
    CHECK(model.materials[0].name == "Red");
    CHECK(model.materials[0].pbrMetallicRoughness.baseColorTexture.texture == 0);
    CHECK(model.materials[0].pbrMetallicRoughness.metallicFactor == 1.0F);
    CHECK(model.materials[0].pbrMetallicRoughness.roughnessFactor == 1.0F);
    CHECK(model.materials[0].alphaMode == AlphaMode::Opaque);
    CHECK_FALSE(model.materials[0].doubleSided);

    CHECK(model.materials[1].name == "Blue");
    CHECK(model.materials[1].pbrMetallicRoughness.baseColorTexture.texture == 1);
    CHECK(model.materials[1].pbrMetallicRoughness.metallicRoughnessTexture.texture == 0);
    CHECK(model.materials[1].alphaMode == AlphaMode::Mask);
    CHECK(model.materials[1].alphaCutoff == 0.25F);
    CHECK(model.materials[1].doubleSided);

    REQUIRE(model.scenes.size() == 2);
    CHECK(model.scenes[0].name == "A");
    CHECK(model.scenes[0].roots == std::vector<uint32_t>{1, 2});
    CHECK(model.scenes[1].name == "B");
    CHECK(model.scenes[1].roots == std::vector<uint32_t>{1});
    CHECK(model.defaultScene == 1);

    REQUIRE(model.nodes.size() == 3);
    CHECK(model.nodes[0].name == "Leaf");
    CHECK(model.nodes[0].mesh == 0);
    CHECK(model.nodes[0].translation == glm::vec3{0.0F, 2.0F, 0.0F});
    CHECK(model.nodes[1].name == "Root");
    CHECK(model.nodes[1].mesh == kInvalidIndex);
    CHECK(model.nodes[1].children == std::vector<uint32_t>{0});
    CHECK(model.nodes[1].translation == glm::vec3{3.0F, 0.0F, 0.0F});
    CHECK(model.nodes[2].name == "Other");
    CHECK(model.nodes[2].mesh == 0);
}

}  // namespace

TEST_CASE("A01 LoadImage decodes an RGBA PNG", "[asset]")
{
    Files files;
    files.Add("models/grid a.png");
    ScopedFileSystem registration(&files);

    Image image;
    REQUIRE(LoadImage("models/grid a.png", image));
    CHECK(image.width == 2);
    CHECK(image.height == 2);
    CHECK(image.pixels == expectedPixels);
}

TEST_CASE("A02 All three glTF encodings produce the same value model", "[asset]")
{
    Files files;
    files.AddPair();
    files.Add("models/inline.gltf");
    files.Add("models/pair.glb");
    ScopedFileSystem registration(&files);

    Model external;
    REQUIRE(LoadModel("models/pair.gltf", external));
    CheckPair(external);

    Model embedded;
    REQUIRE(LoadModel("models/inline.gltf", embedded));
    CheckPair(embedded);

    Model binary;
    REQUIRE(LoadModel("models/pair.glb", binary));
    CheckPair(binary);
}

TEST_CASE("A03 Failures report a reason and leave the output untouched", "[asset][negative]")
{
    Files            files;
    ScopedFileSystem registration(&files);

    Model       model;
    Image       image;
    std::string error;
    CHECK_FALSE(LoadModel("models/missing.glb", model, &error));
    CHECK_FALSE(error.empty());
    CHECK(model.meshes.empty());
    CHECK(model.textures.empty());
    CHECK(model.scenes.empty());

    error.clear();
    CHECK_FALSE(LoadImage("models/missing.png", image, &error));
    CHECK_FALSE(error.empty());
    CHECK(image.pixels.empty());
}

TEST_CASE("A04 An invalid image and a missing buffer are rejected", "[asset][negative]")
{
    Files files;
    files.bytes["models/bad.png"] = {1, 2, 3};
    files.Add("models/pair.gltf");
    ScopedFileSystem registration(&files);

    Image image;
    CHECK_FALSE(LoadImage("models/bad.png", image));

    Model       model;
    std::string error;
    CHECK_FALSE(LoadModel("models/pair.gltf", model, &error));
    CHECK_FALSE(error.empty());
}
