#include <array>
#include <cstddef>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <volk.h>

#include "buffer.h"
#include "context.h"
#include "descriptor_set.h"
#include "device.h"
#include "graphics_pipeline.h"
#include "image.h"
#include "render_pass.h"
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

    ImageDesc invalid{};
    CHECK_FALSE(device.CreateImage(invalid));
    invalid.format = VK_FORMAT_R8G8B8A8_UNORM;
    CHECK_FALSE(device.CreateImage(invalid));
    invalid.extent = {64, 64};
    CHECK_FALSE(device.CreateImage(invalid));

    const ImageDesc valid{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    REQUIRE(device.CreateImage(valid));

    SamplerDesc samplerInfo{
        .minFilter = VK_FILTER_LINEAR,
    };
    CHECK_FALSE(device.CreateSampler(samplerInfo));

    samplerInfo = {};
    REQUIRE(device.CreateSampler(samplerInfo));
}

TEST_CASE("RHI image creation follows requested usage features", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    const ImageDesc colorAttachment{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
    };
    REQUIRE(device.CreateImage(colorAttachment));

    const ImageDesc colorAttachmentAndSampled{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    REQUIRE(device.CreateImage(colorAttachmentAndSampled));
}

TEST_CASE("RHI render pass accepts a normal color attachment", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;
    REQUIRE(device.NextFrameContext());

    const ImageDesc colorAttachment{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
    };
    const ImageDesc sampledOnly{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto image   = device.CreateImage(colorAttachment);
    auto texture = device.CreateImage(sampledOnly);
    REQUIRE(image);
    REQUIRE(texture);

    auto cmd = device.AllocateCommandBuffer();
    REQUIRE(cmd);
    REQUIRE(cmd->ImageBarrier(*image, {
                                          .srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                          .dstStageMask     = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                          .dstAccessMask    = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                          .newLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                          .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
                                      }));

    RenderPassInfo pass{};
    pass.colorAttachmentCount     = 1;
    pass.colorAttachments[0]      = &image->GetView();
    pass.colorAttachmentClearMask = 1;
    pass.colorAttachmentStoreMask = 1;
    pass.renderArea.extent        = {64, 64};
    CHECK(cmd->BeginRenderPass(pass));
    cmd->EndRenderPass();

    auto wrongAreaCmd = device.AllocateCommandBuffer();
    REQUIRE(wrongAreaCmd);
    RenderPassInfo wrongArea    = pass;
    wrongArea.renderArea.extent = {32, 32};
    CHECK_FALSE(wrongAreaCmd->BeginRenderPass(wrongArea));

    auto wrongViewCmd = device.AllocateCommandBuffer();
    REQUIRE(wrongViewCmd);
    RenderPassInfo wrongView      = pass;
    wrongView.colorAttachments[0] = &texture->GetView();
    CHECK_FALSE(wrongViewCmd->BeginRenderPass(wrongView));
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

    const ImageDesc imageInfo{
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

    auto command = device.AllocateCommandBuffer();
    REQUIRE(command);

    auto staging = device.CreateBuffer({
        .size       = 64 * 64 * 4,
        .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    });
    REQUIRE(staging);

    const ImageDesc imageInfo{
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

TEST_CASE("RHI identical buffer descriptions create independent resources", "[rhi][resource]")
{
    DeviceFixture    fixture;
    const BufferDesc desc{
        .size       = 64,
        .usage      = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    };

    auto first  = fixture.device.CreateBuffer(desc);
    auto second = fixture.device.CreateBuffer(desc);
    REQUIRE(first);
    REQUIRE(second);
    CHECK(first != second);

    first.Reset();
    CHECK(second->IsValid());
}

namespace {

bool ReadShader(const char* name, std::vector<uint32_t>& out)
{
    const std::string path = std::string(SPARK_TEST_SHADER_DIR) + name;
    std::ifstream     stream(path, std::ios::binary);
    if(!stream)
        return false;

    stream.seekg(0, std::ios::end);
    const std::streamsize size = stream.tellg();
    if(size <= 0 || size % static_cast<std::streamsize>(sizeof(uint32_t)) != 0)
        return false;

    stream.seekg(0);
    out.resize(static_cast<size_t>(size) / sizeof(uint32_t));
    stream.read(reinterpret_cast<char*>(out.data()), size);
    return static_cast<bool>(stream);
}

ImageHandle CreateColorAttachment(Device& device)
{
    return device.CreateImage({
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
    });
}

// struct HashCollisionGuard
// {
//     HashCollisionGuard() { GraphicsPipeline::ForceHashCollisionForTesting(true); }
//     ~HashCollisionGuard() { GraphicsPipeline::ForceHashCollisionForTesting(false); }
// };

}  // namespace

TEST_CASE("RHI equivalent graphics pipelines share one wrapper", "[rhi][resource][pipeline]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    std::vector<uint32_t> vertexSpirv;
    std::vector<uint32_t> fragmentSpirv;
    REQUIRE(ReadShader("triangle_VSMain.vert.spv", vertexSpirv));
    REQUIRE(ReadShader("triangle_PSMain.frag.spv", fragmentSpirv));

    auto image = CreateColorAttachment(device);
    REQUIRE(image);
    RenderPassInfo pass;
    pass.colorAttachments[0]  = &image->GetView();
    pass.colorAttachmentCount = 1;

    const GraphicsPipelineDesc desc{
        .vertexSpirv   = vertexSpirv,
        .fragmentSpirv = fragmentSpirv,
        .vertexEntry   = "VSMain",
        .fragmentEntry = "PSMain",
    };

    auto first  = device.RequestGraphicsPipeline(pass, desc);
    auto second = device.RequestGraphicsPipeline(pass, desc);
    REQUIRE(first);
    REQUIRE(second);
    CHECK(first == second);

    second.Reset();
    REQUIRE(first);
    CHECK(first->GetPipeline() != VK_NULL_HANDLE);
}

TEST_CASE("RHI graphics pipelines with equal hashes stay distinct", "[rhi][resource][pipeline]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;
    auto          image  = CreateColorAttachment(device);
    REQUIRE(image);

    RenderPassInfo pass;
    pass.colorAttachments[0]  = &image->GetView();
    pass.colorAttachmentCount = 1;

    // Each request owns its shader storage only until it returns; cache entries must
    // keep their own copies so later lookups never read the released spans.
    const auto requestPipeline = [&](VkCullModeFlags cullMode) {
        std::vector<uint32_t> vertexSpirv;
        std::vector<uint32_t> fragmentSpirv;
        REQUIRE(ReadShader("triangle_VSMain.vert.spv", vertexSpirv));
        REQUIRE(ReadShader("triangle_PSMain.frag.spv", fragmentSpirv));
        const GraphicsPipelineDesc desc{
            .vertexSpirv   = vertexSpirv,
            .fragmentSpirv = fragmentSpirv,
            .vertexEntry   = "VSMain",
            .fragmentEntry = "PSMain",
            .cullMode      = cullMode,
        };
        return device.RequestGraphicsPipeline(pass, desc);
    };

    // HashCollisionGuard guard;
    auto first  = requestPipeline(VK_CULL_MODE_NONE);
    auto second = requestPipeline(VK_CULL_MODE_BACK_BIT);
    REQUIRE(first);
    REQUIRE(second);
    CHECK(first != second);

    CHECK(requestPipeline(VK_CULL_MODE_NONE) == first);
    CHECK(requestPipeline(VK_CULL_MODE_BACK_BIT) == second);
}

}  // namespace
