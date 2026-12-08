#include <array>
#include <cstddef>

#include <catch2/catch_test_macros.hpp>
#include <volk.h>

#include "buffer.h"
#include "context.h"
#include "descriptor_set.h"
#include "device.h"
#include "image.h"
#include "sampler.h"

namespace {

using namespace spark::rhi;

constexpr std::array<VkDescriptorSetLayoutBinding, 1> kTextureBindings{{
    {
        .binding         = 0,
        .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .descriptorCount = 1,
        .stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT,
    },
}};

struct DeviceFixture
{
    DeviceFixture()
    {
        REQUIRE(context->InitInstance(nullptr, 0));
        REQUIRE(context->InitDevice(nullptr, 0, VK_NULL_HANDLE));
        REQUIRE(device.SetContext(*context));
    }

    spark::rhi::ContextHandle context = spark::MakeHandle<Context>();
    Device                    device;
};

TEST_CASE("RHI image and sampler requests reject invalid descriptions", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    ImageInfo invalid{};
    CHECK_FALSE(device.CreateImage(invalid));
    invalid.format = VK_FORMAT_R8G8B8A8_UNORM;
    CHECK_FALSE(device.CreateImage(invalid));
    invalid.extent = {64, 64};
    CHECK_FALSE(device.CreateImage(invalid));

    const ImageInfo valid{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    REQUIRE(device.CreateImage(valid));

    SamplerInfo samplerInfo{
        .minFilter = VK_FILTER_LINEAR,
    };
    CHECK_FALSE(device.CreateSampler(samplerInfo));

    samplerInfo = {};
    REQUIRE(device.CreateSampler(samplerInfo));
}

TEST_CASE("RHI descriptor set layout caching rejects invalid bindings", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    CHECK(device.RequestDescriptorSetLayout({}) == nullptr);

    std::array<VkDescriptorSetLayoutBinding, 2> duplicate{kTextureBindings[0], kTextureBindings[0]};
    CHECK(device.RequestDescriptorSetLayout(duplicate) == nullptr);

    auto invalid           = kTextureBindings[0];
    invalid.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    std::array<VkDescriptorSetLayoutBinding, 1> wrongType{invalid};
    CHECK(device.RequestDescriptorSetLayout(wrongType) == nullptr);

    VkSampler immutableSampler = VK_NULL_HANDLE;
    invalid                    = kTextureBindings[0];
    invalid.pImmutableSamplers = &immutableSampler;
    std::array<VkDescriptorSetLayoutBinding, 1> immutable{invalid};
    CHECK(device.RequestDescriptorSetLayout(immutable) == nullptr);

    const auto* layout   = device.RequestDescriptorSetLayout(kTextureBindings);
    const auto* repeated = device.RequestDescriptorSetLayout(kTextureBindings);
    REQUIRE(layout != nullptr);
    CHECK(layout == repeated);
    CHECK(layout->FindBinding(0) != nullptr);
    CHECK(layout->FindBinding(1) == nullptr);
}

TEST_CASE("RHI pipeline layouts are shared by equivalent definitions", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    const auto* emptyA = device.RequestPipelineLayout({});
    const auto* emptyB = device.RequestPipelineLayout({});
    REQUIRE(emptyA != nullptr);
    CHECK(emptyA == emptyB);
    CHECK(emptyA->GetDescriptorSetLayout(0) == nullptr);

    std::array<const DescriptorSetLayout*, 1> withNull{nullptr};
    CHECK(device.RequestPipelineLayout(withNull) == nullptr);

    const auto* dsl = device.RequestDescriptorSetLayout(kTextureBindings);
    REQUIRE(dsl != nullptr);
    std::array<const DescriptorSetLayout*, 1> setLayouts{dsl};
    const auto*                               withTexture = device.RequestPipelineLayout(setLayouts);
    REQUIRE(withTexture != nullptr);
    CHECK(withTexture->GetDescriptorSetLayout(0) == dsl);
    CHECK(device.RequestPipelineLayout(setLayouts) == withTexture);
    CHECK(withTexture != emptyA);
}

TEST_CASE("RHI combined image sampler writes are validated and frozen", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    const ImageInfo imageInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto image   = device.CreateImage(imageInfo);
    auto sampler = device.CreateSampler({});
    REQUIRE(image);
    REQUIRE(sampler);

    const auto* layout = device.RequestDescriptorSetLayout(kTextureBindings);
    REQUIRE(layout != nullptr);
    auto set = device.AllocateDescriptorSet(*layout);
    REQUIRE(set);

    CHECK_FALSE(set->WriteCombinedImageSampler(1, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    CHECK_FALSE(set->WriteCombinedImageSampler(0, image->GetView(), *sampler, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL));
    CHECK(set->WriteCombinedImageSampler(0, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    CHECK(set->HasWrittenBinding(0));

    set->MarkFrozen();
    CHECK_FALSE(set->WriteCombinedImageSampler(0, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
}

TEST_CASE("RHI buffer to image copy validates regions", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;
    REQUIRE(device.NextFrameContext());

    auto command = device.RequestCommandBuffer();
    REQUIRE(command);

    auto staging = device.CreateBuffer({
        .size       = 64 * 64 * 4,
        .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    });
    REQUIRE(staging);

    const ImageInfo imageInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto image = device.CreateImage(imageInfo);
    REQUIRE(image);

    VkBufferImageCopy region{
        .bufferOffset = 0,
        .imageSubresource =
            {
                .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
                .mipLevel       = 0,
                .baseArrayLayer = 0,
                .layerCount     = 1,
            },
        .imageExtent = {64, 64, 1},
    };

    CHECK_FALSE(command->CopyBufferToImage(*staging, *image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, region));
    region.bufferOffset = 2;
    CHECK_FALSE(command->CopyBufferToImage(*staging, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, region));
    region.bufferOffset      = 0;
    region.imageExtent.width = 65;
    CHECK_FALSE(command->CopyBufferToImage(*staging, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, region));
}

}  // namespace
