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

constexpr std::array<VkDescriptorSetLayoutBinding, 2> kMixedBindings{{
    {
        .binding         = 0,
        .descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .descriptorCount = 1,
        .stageFlags      = VK_SHADER_STAGE_VERTEX_BIT,
    },
    {
        .binding         = 1,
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
    invalid.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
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

    constexpr VkPushConstantRange vsRange[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 64}};
    const auto*                   pushed    = device.RequestPipelineLayout({}, vsRange);
    REQUIRE(pushed != nullptr);
    CHECK(pushed->GetPushConstantRanges().size() == 1);
    CHECK(pushed != emptyA);
    CHECK(device.RequestPipelineLayout({}, vsRange) == pushed);

    constexpr VkPushConstantRange sameAgain[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 64}};
    CHECK(device.RequestPipelineLayout({}, sameAgain) == pushed);

    constexpr VkPushConstantRange twoRanges[] = {
        {VK_SHADER_STAGE_VERTEX_BIT, 0, 64},
        {VK_SHADER_STAGE_FRAGMENT_BIT, 64, 64},
    };
    constexpr VkPushConstantRange swappedRanges[] = {
        {VK_SHADER_STAGE_FRAGMENT_BIT, 64, 64},
        {VK_SHADER_STAGE_VERTEX_BIT, 0, 64},
    };
    const auto* layered = device.RequestPipelineLayout({}, twoRanges);
    REQUIRE(layered != nullptr);
    CHECK(device.RequestPipelineLayout({}, swappedRanges) == layered);

    constexpr VkPushConstantRange different[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 32}};
    CHECK(device.RequestPipelineLayout({}, different) != pushed);
}

TEST_CASE("RHI pipeline layouts validate push constant ranges", "[rhi][resource]")
{
    DeviceFixture              fixture;
    Device&                    device = fixture.device;
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(fixture.context->GetPhysicalDevice(), &properties);
    const uint32_t maxPushConstantsSize = properties.limits.maxPushConstantsSize;

    constexpr VkPushConstantRange noStages[]         = {{static_cast<VkShaderStageFlags>(0), 0, 4}};
    constexpr VkPushConstantRange zeroSize[]         = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 0}};
    constexpr VkPushConstantRange misalignedOffset[] = {{VK_SHADER_STAGE_VERTEX_BIT, 2, 4}};
    constexpr VkPushConstantRange misalignedSize[]   = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 3}};
    constexpr VkPushConstantRange unsupportedStage[] = {{VK_SHADER_STAGE_COMPUTE_BIT, 0, 4}};
    constexpr VkPushConstantRange duplicateStage[]   = {
        {VK_SHADER_STAGE_VERTEX_BIT, 0, 4},
        {VK_SHADER_STAGE_VERTEX_BIT, 4, 4},
    };
    const VkPushConstantRange outOfBounds[] = {{VK_SHADER_STAGE_VERTEX_BIT, maxPushConstantsSize, 4}};

    CHECK(device.RequestPipelineLayout({}, noStages) == nullptr);
    CHECK(device.RequestPipelineLayout({}, zeroSize) == nullptr);
    CHECK(device.RequestPipelineLayout({}, misalignedOffset) == nullptr);
    CHECK(device.RequestPipelineLayout({}, misalignedSize) == nullptr);
    CHECK(device.RequestPipelineLayout({}, unsupportedStage) == nullptr);
    CHECK(device.RequestPipelineLayout({}, duplicateStage) == nullptr);
    CHECK(device.RequestPipelineLayout({}, outOfBounds) == nullptr);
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

TEST_CASE("RHI mixed descriptor layouts accept uniform buffer and sampler bindings", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    const auto* layout = device.RequestDescriptorSetLayout(kMixedBindings);
    REQUIRE(layout != nullptr);
    CHECK(device.RequestDescriptorSetLayout(kMixedBindings) == layout);
    REQUIRE(layout->FindBinding(0) != nullptr);
    REQUIRE(layout->FindBinding(1) != nullptr);
    CHECK(layout->FindBinding(0)->descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    CHECK(layout->FindBinding(1)->descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);

    auto wrongType              = kMixedBindings;
    wrongType[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    CHECK(device.RequestDescriptorSetLayout(wrongType) == nullptr);

    auto unsupportedStage          = kMixedBindings;
    unsupportedStage[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    CHECK(device.RequestDescriptorSetLayout(unsupportedStage) == nullptr);

    auto noStage          = kMixedBindings;
    noStage[0].stageFlags = 0;
    CHECK(device.RequestDescriptorSetLayout(noStage) == nullptr);

    auto bothStages          = kMixedBindings;
    bothStages[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    CHECK(device.RequestDescriptorSetLayout(bothStages) != nullptr);

    auto fragmentUbo          = kMixedBindings;
    fragmentUbo[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    CHECK(device.RequestDescriptorSetLayout(fragmentUbo) != nullptr);
}

TEST_CASE("RHI uniform buffer descriptor writes are validated and frozen", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    const BufferDesc uboDesc{
        .size       = 64,
        .usage      = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    };
    auto            ubo          = device.CreateBuffer(uboDesc);
    auto            missingUsage = device.CreateBuffer({
        .size       = 64,
        .usage      = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    });
    const ImageDesc imageInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto image   = device.CreateImage(imageInfo);
    auto sampler = device.CreateSampler({});
    REQUIRE(ubo);
    REQUIRE(missingUsage);
    REQUIRE(image);
    REQUIRE(sampler);

    const auto* layout = device.RequestDescriptorSetLayout(kMixedBindings);
    REQUIRE(layout != nullptr);
    auto set = device.AllocateDescriptorSet(*layout);
    REQUIRE(set);
    CHECK_FALSE(set->HasWrittenBinding(0));
    CHECK_FALSE(set->HasWrittenBinding(1));

    CHECK(set->WriteCombinedImageSampler(1, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    CHECK(set->HasWrittenBinding(1));
    CHECK_FALSE(set->HasWrittenBinding(0));

    DeviceFixture      other;
    const BufferHandle foreignBuffer = other.device.CreateBuffer(uboDesc);
    REQUIRE(foreignBuffer);
    CHECK_FALSE(set->WriteUniformBuffer(1, *ubo, 0, 64));
    CHECK_FALSE(set->WriteUniformBuffer(2, *ubo, 0, 64));
    CHECK_FALSE(set->WriteUniformBuffer(0, *foreignBuffer, 0, 64));
    CHECK_FALSE(set->WriteUniformBuffer(0, *missingUsage, 0, 64));
    CHECK_FALSE(set->WriteUniformBuffer(0, *ubo, 64, 64));
    CHECK_FALSE(set->WriteUniformBuffer(0, *ubo, 0, 0));
    CHECK_FALSE(set->WriteUniformBuffer(0, *ubo, 0, 65));
    CHECK_FALSE(set->HasWrittenBinding(0));

    const VkDeviceSize alignment = fixture.context->GetPhysicalDeviceProperties().limits.minUniformBufferOffsetAlignment;
    if(alignment > 1)
        CHECK_FALSE(set->WriteUniformBuffer(0, *ubo, 1, 64));

    CHECK(set->WriteUniformBuffer(0, *ubo, 0, VK_WHOLE_SIZE));
    CHECK(set->HasWrittenBinding(0));
    CHECK(set->HasWrittenBinding(1));

    set->MarkFrozen();
    CHECK_FALSE(set->WriteUniformBuffer(0, *ubo, 0, 64));
    CHECK_FALSE(set->WriteCombinedImageSampler(1, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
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

    ImageDesc srgbInfo = imageInfo;
    srgbInfo.format    = VK_FORMAT_R8G8B8A8_SRGB;
    auto srgbImage     = device.CreateImage(srgbInfo);
    REQUIRE(srgbImage);
    region.imageExtent.width = 64;
    CHECK(command->CopyBufferToImage(*staging, *srgbImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, region));
    command->End();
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

VkFormat SelectTestDepthFormat(const Context& context)
{
    constexpr VkFormat candidates[] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM};
    for(VkFormat format : candidates)
    {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(context.GetPhysicalDevice(), format, &properties);
        if((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0)
            return format;
    }
    return VK_FORMAT_UNDEFINED;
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

TEST_CASE("RHI graphics pipelines distinguish depth state", "[rhi][resource][pipeline]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    std::vector<uint32_t> vertexSpirv;
    std::vector<uint32_t> fragmentSpirv;
    REQUIRE(ReadShader("triangle_VSMain.vert.spv", vertexSpirv));
    REQUIRE(ReadShader("triangle_PSMain.frag.spv", fragmentSpirv));

    auto color = CreateColorAttachment(device);
    REQUIRE(color);
    const VkFormat depthFormat = SelectTestDepthFormat(*fixture.context);
    REQUIRE(depthFormat != VK_FORMAT_UNDEFINED);
    auto depth = device.CreateImage({
        .format = depthFormat,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
    });
    REQUIRE(depth);

    RenderPassInfo pass;
    pass.colorAttachments[0]    = &color->GetView();
    pass.colorAttachmentCount   = 1;
    pass.depthStencilAttachment = &depth->GetView();
    pass.depthStencilOps        = static_cast<uint32_t>(RenderPassDepthStencilOps::Clear);
    pass.clearDepthStencilValue = {1.f, 0};

    const auto makeDesc = [&](bool test, bool write, VkCompareOp compare) {
        return GraphicsPipelineDesc{
            .vertexSpirv      = vertexSpirv,
            .fragmentSpirv    = fragmentSpirv,
            .vertexEntry      = "VSMain",
            .fragmentEntry    = "PSMain",
            .depthTestEnable  = test,
            .depthWriteEnable = write,
            .depthCompareOp   = compare,
        };
    };

    auto less      = device.RequestGraphicsPipeline(pass, makeDesc(true, true, VK_COMPARE_OP_LESS));
    auto lessAgain = device.RequestGraphicsPipeline(pass, makeDesc(true, true, VK_COMPARE_OP_LESS));
    auto greater   = device.RequestGraphicsPipeline(pass, makeDesc(true, true, VK_COMPARE_OP_GREATER));
    auto noTest    = device.RequestGraphicsPipeline(pass, makeDesc(false, false, VK_COMPARE_OP_LESS));
    REQUIRE(less);
    REQUIRE(lessAgain);
    REQUIRE(greater);
    REQUIRE(noTest);
    CHECK(less == lessAgain);
    CHECK(less != greater);
    CHECK(less != noTest);
    CHECK(device.RequestGraphicsPipeline(pass, makeDesc(true, true, VK_COMPARE_OP_LESS)) == less);
    CHECK(device.RequestGraphicsPipeline(pass, makeDesc(false, true, VK_COMPARE_OP_LESS)) == nullptr);

    RenderPassInfo colorPass;
    colorPass.colorAttachments[0]  = &color->GetView();
    colorPass.colorAttachmentCount = 1;
    auto colorOnly = device.RequestGraphicsPipeline(colorPass, makeDesc(false, false, VK_COMPARE_OP_LESS));
    REQUIRE(colorOnly);
    CHECK(device.RequestGraphicsPipeline(colorPass, makeDesc(true, false, VK_COMPARE_OP_LESS)) == nullptr);

    GraphicsPipelineDesc disabledWithOtherCompare = makeDesc(false, false, VK_COMPARE_OP_GREATER);
    CHECK(GraphicsPipeline::CalculateGraphicsPipelineHash(pass, makeDesc(false, false, VK_COMPARE_OP_LESS))
          == GraphicsPipeline::CalculateGraphicsPipelineHash(pass, disabledWithOtherCompare));
}

}  // namespace
