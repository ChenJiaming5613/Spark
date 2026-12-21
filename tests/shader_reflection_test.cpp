#include <array>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <volk.h>

#include "rhi/context.h"
#include "rhi/descriptor_set.h"
#include "rhi/device.h"
#include "rhi/shader_reflection.h"

namespace {

using namespace spark::rhi;

std::vector<uint32_t> ReadSpirv(const std::string& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    REQUIRE(file.is_open());
    const std::streamsize byteSize = file.tellg();
    REQUIRE(byteSize > 0);
    REQUIRE((byteSize % static_cast<std::streamsize>(sizeof(uint32_t))) == 0);
    file.seekg(0, std::ios::beg);
    std::vector<uint32_t> words(static_cast<size_t>(byteSize) / sizeof(uint32_t));
    REQUIRE(file.read(reinterpret_cast<char*>(words.data()), byteSize).good());
    return words;
}

struct ReflectionDeviceFixture
{
    ReflectionDeviceFixture()
    {
        REQUIRE(context->InitInstance(nullptr, 0));
        REQUIRE(context->InitDevice(nullptr, 0, VK_NULL_HANDLE));
        REQUIRE(device.SetContext(*context));
    }

    ContextHandle context = spark::MakeHandle<Context>();
    Device        device;
};

}  // namespace

TEST_CASE("Shader reflection extracts forward PBR sets, push constants, and interface masks without Device")
{
    const auto vs = ReadSpirv(std::string(SPARK_TEST_FORWARD_SHADER_DIR) + "forward_VSMain.vert.spv");
    const auto ps = ReadSpirv(std::string(SPARK_TEST_FORWARD_SHADER_DIR) + "forward_PSMain.frag.spv");

    ShaderReflection reflection;
    REQUIRE(ReflectProgram(std::array{ShaderStageInfo{vs, "VSMain"}, ShaderStageInfo{ps, "PSMain"}}, reflection));

    CHECK(reflection.stages == (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT));
    CHECK(reflection.vertexInputMask == 0x1FU);
    CHECK(reflection.fragmentOutputMask == 0x1U);

    REQUIRE(reflection.setBindings.size() == 2);
    REQUIRE(reflection.setBindings[0].size() == 3);
    CHECK(reflection.setBindings[0][0].binding == 0);
    CHECK(reflection.setBindings[0][0].descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    CHECK(reflection.setBindings[0][0].descriptorCount == 1);
    CHECK(reflection.setBindings[0][0].stageFlags == (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT));
    CHECK(reflection.setBindings[0][0].pImmutableSamplers == nullptr);

    CHECK(reflection.setBindings[0][1].binding == 1);
    CHECK(reflection.setBindings[0][1].descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    CHECK(reflection.setBindings[0][1].descriptorCount == 1);
    CHECK(reflection.setBindings[0][1].stageFlags == VK_SHADER_STAGE_FRAGMENT_BIT);

    CHECK(reflection.setBindings[0][2].binding == 2);
    CHECK(reflection.setBindings[0][2].descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    CHECK(reflection.setBindings[0][2].descriptorCount == 1);
    CHECK(reflection.setBindings[0][2].stageFlags == VK_SHADER_STAGE_FRAGMENT_BIT);

    // Slang DCE eliminates occlusionTex (binding 3) while indirect lighting is not yet active.
    constexpr std::array<uint32_t, 4> expectedTextureBindings{0, 1, 2, 4};
    REQUIRE(reflection.setBindings[1].size() == expectedTextureBindings.size());
    for(size_t i = 0; i < expectedTextureBindings.size(); ++i)
    {
        CHECK(reflection.setBindings[1][i].binding == expectedTextureBindings[i]);
        CHECK(reflection.setBindings[1][i].descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
        CHECK(reflection.setBindings[1][i].descriptorCount == 1);
        CHECK(reflection.setBindings[1][i].stageFlags == VK_SHADER_STAGE_FRAGMENT_BIT);
    }

    REQUIRE(reflection.pushConstantRanges.size() == 1);
    CHECK(reflection.pushConstantRanges[0].stageFlags == VK_SHADER_STAGE_VERTEX_BIT);
    CHECK(reflection.pushConstantRanges[0].offset == 0);
    CHECK(reflection.pushConstantRanges[0].size == 64);
}

TEST_CASE("Shader reflection handles descriptor arrays and multiple sets without Device")
{
    const auto arrVs = ReadSpirv(std::string(SPARK_TEST_ARRAY_SHADER_DIR) + "descriptor_arrays_VSMain.vert.spv");
    const auto arrPs = ReadSpirv(std::string(SPARK_TEST_ARRAY_SHADER_DIR) + "descriptor_arrays_PSMain.frag.spv");

    ShaderReflection arrayRefl;
    REQUIRE(ReflectProgram(std::array{ShaderStageInfo{arrVs, "VSMain"}, ShaderStageInfo{arrPs, "PSMain"}}, arrayRefl));
    REQUIRE(arrayRefl.setBindings.size() == 1);
    REQUIRE(arrayRefl.setBindings[0].size() == 2);
    CHECK(arrayRefl.setBindings[0][0].binding == 2);
    CHECK(arrayRefl.setBindings[0][0].descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    CHECK(arrayRefl.setBindings[0][0].descriptorCount == 3);
    CHECK(arrayRefl.setBindings[0][1].binding == 3);
    CHECK(arrayRefl.setBindings[0][1].descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
    CHECK(arrayRefl.setBindings[0][1].descriptorCount == 3);
    CHECK(arrayRefl.pushConstantRanges.empty());

    const auto multiVs = ReadSpirv(std::string(SPARK_TEST_ARRAY_SHADER_DIR) + "multiple_sets_VSMain.vert.spv");
    const auto multiPs = ReadSpirv(std::string(SPARK_TEST_ARRAY_SHADER_DIR) + "multiple_sets_PSMain.frag.spv");

    ShaderReflection multiRefl;
    REQUIRE(ReflectProgram(std::array{ShaderStageInfo{multiVs, "VSMain"}, ShaderStageInfo{multiPs, "PSMain"}}, multiRefl));
    REQUIRE(multiRefl.setBindings.size() == 3);
    REQUIRE(multiRefl.setBindings[0].size() == 1);
    REQUIRE(multiRefl.setBindings[1].size() == 1);
    REQUIRE(multiRefl.setBindings[2].size() == 1);
    CHECK(multiRefl.setBindings[0][0].descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    CHECK(multiRefl.setBindings[1][0].descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    CHECK(multiRefl.setBindings[2][0].descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
}

TEST_CASE("Shader reflection rejects invalid SPIR-V, duplicate stages, and cross-stage binding conflicts")
{
    const auto vs     = ReadSpirv(std::string(SPARK_TEST_FORWARD_SHADER_DIR) + "forward_VSMain.vert.spv");
    const auto fivePs = ReadSpirv(std::string(SPARK_TEST_ARRAY_SHADER_DIR) + "five_descriptors_PSMain.frag.spv");

    ShaderReflection sentinel;
    sentinel.stages = VK_SHADER_STAGE_VERTEX_BIT;

    // Empty / corrupted SPIR-V and missing entry point.
    const std::array<uint32_t, 5> badSpirv{0, 0, 0, 0, 0};
    CHECK_FALSE(ReflectShader(ShaderStageInfo{{}, "VSMain"}, sentinel));
    CHECK_FALSE(ReflectShader(ShaderStageInfo{badSpirv, "VSMain"}, sentinel));
    CHECK_FALSE(ReflectShader(ShaderStageInfo{vs, "MissingEntry"}, sentinel));
    CHECK_FALSE(ReflectProgram({}, sentinel));

    // Duplicate stage.
    CHECK_FALSE(ReflectProgram(std::array{ShaderStageInfo{vs, "VSMain"}, ShaderStageInfo{vs, "VSMain"}}, sentinel));

    // Cross-stage conflict at (set=0, binding=0): forward VS uses count=1 UBO, five_descriptors PS uses count=2 UBO.
    CHECK_FALSE(ReflectProgram(std::array{ShaderStageInfo{vs, "VSMain"}, ShaderStageInfo{fivePs, "PSMain"}}, sentinel));

    // Failed calls must not mutate outReflection.
    CHECK(sentinel.stages == VK_SHADER_STAGE_VERTEX_BIT);
}

TEST_CASE("Device::RequestPipelineLayoutFromShaders and FromReflection match manual cache, validate overrides, and support empty intermediate sets")
{
    ReflectionDeviceFixture fixture;
    auto&                   device = fixture.device;

    const auto vs = ReadSpirv(std::string(SPARK_TEST_FORWARD_SHADER_DIR) + "forward_VSMain.vert.spv");
    const auto ps = ReadSpirv(std::string(SPARK_TEST_FORWARD_SHADER_DIR) + "forward_PSMain.frag.spv");

    constexpr std::array<VkDescriptorSetLayoutBinding, 3> manualViewBindings{{
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    }};
    constexpr std::array<VkDescriptorSetLayoutBinding, 4> manualTextureBindings{{
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    }};
    constexpr VkPushConstantRange                         manualPush{VK_SHADER_STAGE_VERTEX_BIT, 0, 64};

    const auto* manualSet0 = device.RequestDescriptorSetLayout(manualViewBindings);
    const auto* manualSet1 = device.RequestDescriptorSetLayout(manualTextureBindings);
    const auto* manualLayout = device.RequestPipelineLayout(std::array{manualSet0, manualSet1}, std::span{&manualPush, 1});
    REQUIRE(manualLayout != nullptr);

    const std::array     stages{ShaderStageInfo{vs, "VSMain"}, ShaderStageInfo{ps, "PSMain"}};
    constexpr std::array overrides{DescriptorBindingOverride{0, 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC}};
    const auto*          reflectedFromStages = device.RequestPipelineLayoutFromShaders(stages, overrides);
    REQUIRE(reflectedFromStages != nullptr);
    CHECK(reflectedFromStages == manualLayout);

    ShaderReflection reflection;
    REQUIRE(ReflectProgram(stages, reflection));
    const auto* reflectedFromStruct = device.RequestPipelineLayoutFromReflection(reflection, overrides);
    CHECK(reflectedFromStruct == manualLayout);

    // Invalid overrides are rejected.
    CHECK(device.RequestPipelineLayoutFromReflection(reflection, std::array{overrides[0], overrides[0]}) == nullptr);
    CHECK(device.RequestPipelineLayoutFromReflection(
              reflection, std::array{DescriptorBindingOverride{3, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC}})
          == nullptr);
    CHECK(device.RequestPipelineLayoutFromReflection(
              reflection, std::array{DescriptorBindingOverride{0, 9, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC}})
          == nullptr);
    CHECK(device.RequestPipelineLayoutFromReflection(
              reflection, std::array{DescriptorBindingOverride{1, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC}})
          == nullptr);
    CHECK(device.RequestPipelineLayoutFromReflection(reflection, std::array{DescriptorBindingOverride{0, 2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER}})
          == nullptr);

    // Sparse sets (set 0 and set 2 populated, set 1 empty) create a cached empty placeholder set layout.
    ShaderReflection sparse;
    sparse.stages = VK_SHADER_STAGE_FRAGMENT_BIT;
    sparse.setBindings.resize(3);
    sparse.setBindings[0] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    sparse.setBindings[2] = {{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};

    const auto* sparseLayout = device.RequestPipelineLayoutFromReflection(sparse);
    REQUIRE(sparseLayout != nullptr);
    CHECK(sparseLayout->GetDescriptorSetCount() == 3);
    REQUIRE(sparseLayout->GetDescriptorSetLayout(1) != nullptr);
    CHECK(sparseLayout->GetDescriptorSetLayout(1)->GetBindings().empty());
    CHECK_FALSE(device.AllocateDescriptorSet(*sparseLayout->GetDescriptorSetLayout(1)));
    CHECK(device.RequestPipelineLayoutFromReflection(sparse) == sparseLayout);
}
