#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <volk.h>

#include "rhi/buffer.h"
#include "rhi/context.h"
#include "rhi/descriptor_set.h"
#include "rhi/device.h"
#include "rhi/fence.h"
#include "rhi/graphics_pipeline.h"
#include "rhi/image.h"
#include "rhi/render_pass.h"
#include "rhi/sampler.h"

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

constexpr std::array                                  kUniformBindings{kMixedBindings[0]};
constexpr std::array<VkDescriptorSetLayoutBinding, 2> kArrayBindings{{
    {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
}};

constexpr std::array<VkDescriptorSetLayoutBinding, 5> kFiveBindings{{
    {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    {3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    {4, VK_DESCRIPTOR_TYPE_SAMPLER, 2, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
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

// Scoped to a single fixture because volk loads these entry points globally.
class DescriptorPoolTrace
{
public:
    struct PoolCreation
    {
        VkDescriptorPool            pool;
        VkDescriptorPoolCreateFlags flags;
        uint32_t                    maxSets;
        uint32_t                    poolSizeCount;
        uint32_t                    uniformBuffers = 0;
        uint32_t                    imageSamplers  = 0;
        uint32_t                    storageBuffers = 0;
        uint32_t                    sampledImages  = 0;
        uint32_t                    samplers       = 0;
    };

    void Install()
    {
        created.reserve(8);
        allocatedFrom.reserve(64);
        freedFrom.reserve(64);
        destroyed.reserve(8);
        m_create   = std::exchange(vkCreateDescriptorPool, Create);
        m_allocate = std::exchange(vkAllocateDescriptorSets, Allocate);
        m_free     = std::exchange(vkFreeDescriptorSets, Free);
        m_destroy  = std::exchange(vkDestroyDescriptorPool, Destroy);
        s_trace    = this;
    }

    ~DescriptorPoolTrace()
    {
        if(s_trace == this)
        {
            vkCreateDescriptorPool   = m_create;
            vkAllocateDescriptorSets = m_allocate;
            vkFreeDescriptorSets     = m_free;
            vkDestroyDescriptorPool  = m_destroy;
            s_trace                  = nullptr;
        }
    }

    VkResult                      nextCreateResult   = VK_SUCCESS;
    VkResult                      nextAllocateResult = VK_SUCCESS;
    VkResult                      nextFreeResult     = VK_SUCCESS;
    size_t                        createCalls        = 0;
    std::vector<PoolCreation>     created;
    std::vector<VkDescriptorPool> allocatedFrom;
    std::vector<VkDescriptorPool> freedFrom;
    std::vector<VkDescriptorPool> destroyed;

private:
    static VKAPI_ATTR VkResult VKAPI_CALL Create(VkDevice                          device,
                                                 const VkDescriptorPoolCreateInfo* info,
                                                 const VkAllocationCallbacks*      callbacks,
                                                 VkDescriptorPool*                 pool)
    {
        auto& trace = *s_trace;
        ++trace.createCalls;
        const VkResult injected = std::exchange(trace.nextCreateResult, VK_SUCCESS);
        if(injected != VK_SUCCESS)
            return injected;

        const VkResult result = trace.m_create(device, info, callbacks, pool);
        if(result == VK_SUCCESS)
        {
            PoolCreation creation{*pool, info->flags, info->maxSets, info->poolSizeCount};
            for(uint32_t i = 0; i < info->poolSizeCount; ++i)
            {
                const auto& size = info->pPoolSizes[i];
                if(size.type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
                    creation.uniformBuffers += size.descriptorCount;
                if(size.type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)
                    creation.imageSamplers += size.descriptorCount;
                if(size.type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER)
                    creation.storageBuffers += size.descriptorCount;
                if(size.type == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE)
                    creation.sampledImages += size.descriptorCount;
                if(size.type == VK_DESCRIPTOR_TYPE_SAMPLER)
                    creation.samplers += size.descriptorCount;
            }
            trace.created.push_back(creation);
        }
        return result;
    }

    static VKAPI_ATTR VkResult VKAPI_CALL Allocate(VkDevice device, const VkDescriptorSetAllocateInfo* info, VkDescriptorSet* sets)
    {
        auto& trace = *s_trace;
        trace.allocatedFrom.push_back(info->descriptorPool);
        const VkResult injected = std::exchange(trace.nextAllocateResult, VK_SUCCESS);
        if(injected != VK_SUCCESS)
        {
            for(uint32_t i = 0; i < info->descriptorSetCount; ++i)
                sets[i] = VK_NULL_HANDLE;
            return injected;
        }
        return trace.m_allocate(device, info, sets);
    }

    static VKAPI_ATTR VkResult VKAPI_CALL Free(VkDevice device, VkDescriptorPool pool, uint32_t count, const VkDescriptorSet* sets)
    {
        auto& trace = *s_trace;
        trace.freedFrom.push_back(pool);
        const VkResult injected = std::exchange(trace.nextFreeResult, VK_SUCCESS);
        if(injected != VK_SUCCESS)
            return injected;
        return trace.m_free(device, pool, count, sets);
    }

    static VKAPI_ATTR void VKAPI_CALL Destroy(VkDevice device, VkDescriptorPool pool, const VkAllocationCallbacks* callbacks)
    {
        auto& trace = *s_trace;
        trace.destroyed.push_back(pool);
        trace.m_destroy(device, pool, callbacks);
    }

    static inline DescriptorPoolTrace* s_trace    = nullptr;
    PFN_vkCreateDescriptorPool         m_create   = nullptr;
    PFN_vkAllocateDescriptorSets       m_allocate = nullptr;
    PFN_vkFreeDescriptorSets           m_free     = nullptr;
    PFN_vkDestroyDescriptorPool        m_destroy  = nullptr;
};

class DescriptorWriteTrace
{
public:
    struct DescriptorBind
    {
        VkPipelineBindPoint bindPoint;
        VkPipelineLayout    layout;
        uint32_t            firstSet;
        uint32_t            setCount;
        VkDescriptorSet     firstDescriptorSet;
        uint32_t            offsetCount;
    };

    struct Write
    {
        VkDescriptorSet        set     = VK_NULL_HANDLE;
        uint32_t               binding = 0;
        uint32_t               element = 0;
        uint32_t               count   = 0;
        VkDescriptorType       type    = VK_DESCRIPTOR_TYPE_MAX_ENUM;
        VkDescriptorBufferInfo buffer{};
        VkDescriptorImageInfo  image{};
    };

    DescriptorWriteTrace()
        : m_update(std::exchange(vkUpdateDescriptorSets, Update))
        , m_query(std::exchange(vkGetDescriptorSetLayoutSupport, Query))
        , m_bind(std::exchange(vkCmdBindDescriptorSets, Bind))
        , m_draw(std::exchange(vkCmdDraw, Draw))
        , m_drawIndexed(std::exchange(vkCmdDrawIndexed, DrawIndexed))
    {
        s_trace = this;
    }

    ~DescriptorWriteTrace()
    {
        vkUpdateDescriptorSets          = m_update;
        vkGetDescriptorSetLayoutSupport = m_query;
        vkCmdBindDescriptorSets         = m_bind;
        vkCmdDraw                       = m_draw;
        vkCmdDrawIndexed                = m_drawIndexed;
        s_trace                         = nullptr;
    }

    Write                       last;
    uint32_t                    updateCalls    = 0;
    uint32_t                    supportQueries = 0;
    uint32_t                    bindCalls      = 0;
    bool                        rejectLayout   = false;
    std::vector<DescriptorBind> binds;
    uint32_t                    drawCalls        = 0;
    uint32_t                    indexedDrawCalls = 0;

private:
    static VKAPI_ATTR void VKAPI_CALL Update(VkDevice                    device,
                                             uint32_t                    writeCount,
                                             const VkWriteDescriptorSet* writes,
                                             uint32_t                    copyCount,
                                             const VkCopyDescriptorSet*  copies)
    {
        auto& trace = *s_trace;
        ++trace.updateCalls;
        if(writeCount == 1)
        {
            const auto& write = writes[0];
            trace.last = {write.dstSet, write.dstBinding, write.dstArrayElement, write.descriptorCount, write.descriptorType};
            if(write.pBufferInfo)
                trace.last.buffer = *write.pBufferInfo;
            if(write.pImageInfo)
                trace.last.image = *write.pImageInfo;
        }
        trace.m_update(device, writeCount, writes, copyCount, copies);
    }

    static VKAPI_ATTR void VKAPI_CALL Query(VkDevice device, const VkDescriptorSetLayoutCreateInfo* info, VkDescriptorSetLayoutSupport* support)
    {
        auto& trace = *s_trace;
        ++trace.supportQueries;
        if(trace.rejectLayout)
            support->supported = VK_FALSE;
        else
            trace.m_query(device, info, support);
    }

    static VKAPI_ATTR void VKAPI_CALL Bind(VkCommandBuffer        cmd,
                                           VkPipelineBindPoint    bindPoint,
                                           VkPipelineLayout       layout,
                                           uint32_t               firstSet,
                                           uint32_t               setCount,
                                           const VkDescriptorSet* sets,
                                           uint32_t               offsetCount,
                                           const uint32_t*        offsets)
    {
        auto& trace = *s_trace;
        ++trace.bindCalls;
        trace.binds.push_back({bindPoint, layout, firstSet, setCount, setCount != 0 ? sets[0] : VK_NULL_HANDLE, offsetCount});
        trace.m_bind(cmd, bindPoint, layout, firstSet, setCount, sets, offsetCount, offsets);
    }

    static VKAPI_ATTR void VKAPI_CALL Draw(VkCommandBuffer cmd, uint32_t vertices, uint32_t instances, uint32_t firstVertex, uint32_t firstInstance)
    {
        auto& trace = *s_trace;
        ++trace.drawCalls;
        trace.m_draw(cmd, vertices, instances, firstVertex, firstInstance);
    }

    static VKAPI_ATTR void VKAPI_CALL
    DrawIndexed(VkCommandBuffer cmd, uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance)
    {
        auto& trace = *s_trace;
        ++trace.indexedDrawCalls;
        trace.m_drawIndexed(cmd, indices, instances, firstIndex, vertexOffset, firstInstance);
    }

    static inline DescriptorWriteTrace* s_trace = nullptr;
    PFN_vkUpdateDescriptorSets          m_update;
    PFN_vkGetDescriptorSetLayoutSupport m_query;
    PFN_vkCmdBindDescriptorSets         m_bind;
    PFN_vkCmdDraw                       m_draw;
    PFN_vkCmdDrawIndexed                m_drawIndexed;
};

TEST_CASE("RHI image and sampler requests reject invalid descriptions", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    ImageCreateInfo invalidCreateInfo{};
    CHECK_FALSE(device.CreateImage(invalidCreateInfo));
    invalidCreateInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    CHECK_FALSE(device.CreateImage(invalidCreateInfo));
    invalidCreateInfo.extent = {64, 64};
    CHECK_FALSE(device.CreateImage(invalidCreateInfo));

    const ImageCreateInfo validCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    REQUIRE(device.CreateImage(validCreateInfo));

    SamplerCreateInfo invalidSampler{};
    invalidSampler.minLod = 2.0F;
    invalidSampler.maxLod = 1.0F;
    CHECK_FALSE(device.RequestSampler(invalidSampler));
    invalidSampler        = {};
    invalidSampler.minLod = -1.0F;
    CHECK_FALSE(device.RequestSampler(invalidSampler));
    invalidSampler           = {};
    invalidSampler.minFilter = VK_FILTER_MAX_ENUM;
    CHECK_FALSE(device.RequestSampler(invalidSampler));

    const Sampler* defaultSampler = device.RequestSampler({});
    REQUIRE(defaultSampler);
    CHECK(device.RequestSampler({}) == defaultSampler);

    const SamplerCreateInfo trilinearRepeat{
        .minFilter    = VK_FILTER_LINEAR,
        .magFilter    = VK_FILTER_LINEAR,
        .mipmapMode   = VK_SAMPLER_MIPMAP_MODE_LINEAR,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .maxLod       = VK_LOD_CLAMP_NONE,
    };
    const Sampler* trilinear = device.RequestSampler(trilinearRepeat);
    REQUIRE(trilinear);
    CHECK(trilinear != defaultSampler);
    CHECK(device.RequestSampler(trilinearRepeat) == trilinear);
    CHECK(trilinear->GetCreateInfo() == trilinearRepeat);
}

TEST_CASE("RHI image creation follows requested usage features", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;

    const ImageCreateInfo colorAttachmentCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
    };
    REQUIRE(device.CreateImage(colorAttachmentCreateInfo));

    const ImageCreateInfo colorAttachmentAndSampledCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    REQUIRE(device.CreateImage(colorAttachmentAndSampledCreateInfo));
}

TEST_CASE("RHI render pass accepts a normal color attachment", "[rhi][resource]")
{
    DeviceFixture fixture;
    Device&       device = fixture.device;
    REQUIRE(device.NextFrameContext());

    const ImageCreateInfo colorAttachmentCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
    };
    const ImageCreateInfo sampledOnlyCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto image   = device.CreateImage(colorAttachmentCreateInfo);
    auto texture = device.CreateImage(sampledOnlyCreateInfo);
    REQUIRE(image);
    REQUIRE(texture);

    auto cmd = device.AllocateCommandBuffer();
    REQUIRE(cmd);
    cmd->ImageBarrier(*image, {
                                  .srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                  .dstStageMask     = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                  .dstAccessMask    = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                  .newLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                  .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
                              });
    REQUIRE_FALSE(cmd->HasError());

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
    invalid.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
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

    const ImageCreateInfo imageCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto        image   = device.CreateImage(imageCreateInfo);
    const auto* sampler = device.RequestSampler({});
    REQUIRE(image);
    REQUIRE(sampler);

    const auto* layout = device.RequestDescriptorSetLayout(kTextureBindings);
    REQUIRE(layout != nullptr);
    auto set = device.AllocateDescriptorSet(*layout);
    REQUIRE(set);

    CHECK_FALSE(set->WriteCombinedImageSampler(1, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    CHECK_FALSE(set->WriteCombinedImageSampler(0, image->GetView(), *sampler, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL));
    CHECK(set->WriteCombinedImageSampler(0, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    CHECK(set->WriteCombinedImageSampler(0, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0));
    CHECK_FALSE(set->WriteCombinedImageSampler(0, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1));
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
    wrongType[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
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

    const BufferCreateInfo uboCreateInfo{
        .size       = 64,
        .usage      = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    };
    auto                  ubo          = device.CreateBuffer(uboCreateInfo);
    auto                  missingUsage = device.CreateBuffer({
        .size       = 64,
        .usage      = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    });
    const ImageCreateInfo imageCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto        image   = device.CreateImage(imageCreateInfo);
    const auto* sampler = device.RequestSampler({});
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
    const BufferHandle foreignBuffer = other.device.CreateBuffer(uboCreateInfo);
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
    CHECK(set->WriteUniformBuffer(0, *ubo, 0, VK_WHOLE_SIZE, 0));
    CHECK_FALSE(set->WriteUniformBuffer(0, *ubo, 0, VK_WHOLE_SIZE, 1));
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

    auto staging = device.CreateBuffer({
        .size       = 64 * 64 * 4,
        .usage      = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    });
    REQUIRE(staging);

    const ImageCreateInfo imageCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    auto image = device.CreateImage(imageCreateInfo);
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

    const auto checkCopy = [&](const Image& target, VkImageLayout layout, const VkBufferImageCopy& copyRegion, bool expectedValid) {
        auto command = device.AllocateCommandBuffer();
        REQUIRE(command);
        command->CopyBufferToImage(*staging, target, layout, copyRegion);
        CHECK(command->HasError() == !expectedValid);
        CHECK(command->End() == expectedValid);
    };

    checkCopy(*image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, region, false);
    region.bufferOffset = 2;
    checkCopy(*image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, region, false);
    region.bufferOffset      = 0;
    region.imageExtent.width = 65;
    checkCopy(*image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, region, false);

    ImageCreateInfo srgbCreateInfo = imageCreateInfo;
    srgbCreateInfo.format          = VK_FORMAT_R8G8B8A8_SRGB;
    auto srgbImage                 = device.CreateImage(srgbCreateInfo);
    REQUIRE(srgbImage);
    region.imageExtent.width = 64;
    checkCopy(*srgbImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, region, true);
}

TEST_CASE("RHI identical buffer descriptions create independent resources", "[rhi][resource]")
{
    DeviceFixture          fixture;
    const BufferCreateInfo bufferCreateInfo{
        .size       = 64,
        .usage      = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        .memoryType = BufferMemoryType::HostVisible,
    };

    auto first  = fixture.device.CreateBuffer(bufferCreateInfo);
    auto second = fixture.device.CreateBuffer(bufferCreateInfo);
    REQUIRE(first);
    REQUIRE(second);
    CHECK(first != second);

    first.Reset();
    CHECK(second->IsValid());
}

namespace {

bool ReadShader(const char* name, std::vector<uint32_t>& out, const char* directory = SPARK_TEST_SHADER_DIR)
{
    const std::string path = std::string(directory) + name;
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

void UploadDescriptorTextures(Device& device, const Buffer& staging, std::span<const ImageHandle> textures)
{
    REQUIRE(device.NextFrameContext());
    auto upload = device.AllocateCommandBuffer();
    REQUIRE(upload);
    constexpr VkImageSubresourceRange colorRange{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    constexpr VkImageLayout           sampledLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    for(size_t i = 0; i < textures.size(); ++i)
    {
        upload->ImageBarrier(*textures[i], {
                                               .srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                               .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               .dstAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                                               .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                                               .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                               .subresourceRange = colorRange,
                                           });
        const VkBufferImageCopy copy{
            .bufferOffset     = i * sizeof(std::array<uint8_t, 4>),
            .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
            .imageExtent      = {1, 1, 1},
        };
        upload->CopyBufferToImage(staging, *textures[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy);
        upload->ImageBarrier(*textures[i], {
                                               .srcStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                               .srcAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                                               .dstStageMask     = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                               .dstAccessMask    = VK_ACCESS_SHADER_READ_BIT,
                                               .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                               .newLayout        = sampledLayout,
                                               .subresourceRange = colorRange,
                                           });
    }
    FenceHandle uploadDone;
    if(!device.Submit(upload, &uploadDone) || !uploadDone || !uploadDone->WaitFence())
    {
        device.WaitIdle();
        FAIL("Could not upload array test textures.");
    }
}

}  // namespace

TEST_CASE("RHI descriptor arrays validate layout and pool capacity", "[rhi][resource][descriptor_array]")
{
    DeviceFixture       fixture;
    DescriptorPoolTrace pools;
    pools.Install();
    DescriptorWriteTrace writes;
    Device&              device = fixture.device;

    for(auto binding : kArrayBindings)
    {
        binding.descriptorCount = 0;
        CHECK(device.RequestDescriptorSetLayout(std::span{&binding, 1}) == nullptr);
        binding.descriptorCount = std::numeric_limits<uint32_t>::max();
        CHECK(device.RequestDescriptorSetLayout(std::span{&binding, 1}) == nullptr);
        binding.descriptorCount /= 16;
        std::array combined{binding, binding};
        ++combined[1].binding;
        CHECK(device.RequestDescriptorSetLayout(combined) == nullptr);
    }
    CHECK(writes.supportQueries == 0);
    CHECK(pools.createCalls == 0);

    writes.rejectLayout = true;
    CHECK(device.RequestDescriptorSetLayout(kArrayBindings) == nullptr);
    CHECK(writes.supportQueries == 1);
    writes.rejectLayout     = false;
    const auto* arrayLayout = device.RequestDescriptorSetLayout(kArrayBindings);
    REQUIRE(arrayLayout);
    CHECK(device.RequestDescriptorSetLayout(kArrayBindings) == arrayLayout);
    CHECK(writes.supportQueries == 2);
    auto scalarBindings               = kArrayBindings;
    scalarBindings[0].descriptorCount = 1;
    scalarBindings[1].descriptorCount = 1;
    const auto* scalarLayout          = device.RequestDescriptorSetLayout(scalarBindings);
    REQUIRE(scalarLayout);
    CHECK(scalarLayout != arrayLayout);

    const std::array setLayouts{arrayLayout};
    auto& limits = const_cast<VkPhysicalDeviceLimits&>(fixture.context->GetPhysicalDeviceProperties().limits);
    // Lower Spark's cached limits only. The actual Vulkan device remains unchanged.
    for(auto limit :
        {&VkPhysicalDeviceLimits::maxDescriptorSetUniformBuffers, &VkPhysicalDeviceLimits::maxDescriptorSetSamplers,
         &VkPhysicalDeviceLimits::maxDescriptorSetSampledImages, &VkPhysicalDeviceLimits::maxPerStageDescriptorUniformBuffers,
         &VkPhysicalDeviceLimits::maxPerStageDescriptorSamplers, &VkPhysicalDeviceLimits::maxPerStageDescriptorSampledImages})
    {
        const uint32_t original = std::exchange(limits.*limit, 2U);
        const auto*    rejected = device.RequestPipelineLayout(setLayouts);
        limits.*limit           = original;
        CHECK(rejected == nullptr);
    }
    REQUIRE(device.RequestPipelineLayout(setLayouts));

    const std::array bindings{
        kArrayBindings[0],
        kArrayBindings[1],
        VkDescriptorSetLayoutBinding{63, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
    };
    const auto* poolLayout = device.RequestDescriptorSetLayout(bindings);
    REQUIRE(poolLayout);
    std::array<DescriptorSetHandle, 17> sets;
    for(auto& set : sets)
    {
        set = device.AllocateDescriptorSet(*poolLayout);
        REQUIRE(set);
    }
    REQUIRE(pools.created.size() == 2);
    for(const auto& pool : pools.created)
    {
        CHECK(pool.maxSets == 16);
        CHECK(pool.poolSizeCount == 2);
        CHECK(pool.uniformBuffers == 64);
        CHECK(pool.imageSamplers == 48);
    }
    CHECK(pools.allocatedFrom.front() == pools.created[0].pool);
    CHECK(pools.allocatedFrom.back() == pools.created[1].pool);

    const auto buffer = device.CreateBuffer({.size = 16, .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT});
    REQUIRE(buffer);
    auto& first = sets.front();
    REQUIRE(first->WriteUniformBuffer(63, *buffer, 0, 16));
    CHECK(first->HasWrittenBinding(63));
    for(uint32_t element = 0; element < 3; ++element)
        REQUIRE(first->WriteUniformBuffer(2, *buffer, 0, 16, element));
    CHECK(first->HasWrittenBinding(2));
    CHECK_FALSE(sets.back()->HasWrittenBinding(2));
    CHECK_FALSE(first->HasWrittenBinding(62));
    CHECK_FALSE(first->HasWrittenBinding(64));
    first.Reset();
    first = device.AllocateDescriptorSet(*poolLayout);
    REQUIRE(first);
    CHECK(pools.allocatedFrom.back() == pools.created[0].pool);
    CHECK(pools.created.size() == 2);
    CHECK_FALSE(first->HasWrittenBinding(2));
    CHECK_FALSE(first->HasWrittenBinding(63));

    auto sparseArray         = kArrayBindings[0];
    sparseArray.binding      = 63;
    const auto* sparseLayout = device.RequestDescriptorSetLayout(std::span{&sparseArray, 1});
    REQUIRE(sparseLayout);
    auto sparse = device.AllocateDescriptorSet(*sparseLayout);
    REQUIRE(sparse);
    for(uint32_t element = 0; element < 3; ++element)
        REQUIRE(sparse->WriteUniformBuffer(63, *buffer, 0, 16, element));
    CHECK(sparse->HasWrittenBinding(63));
    CHECK_FALSE(sparse->HasWrittenBinding(62));

    // Drop descriptor wrappers before the referenced buffer.
    sparse.Reset();
    sets = {};
}

TEST_CASE("RHI descriptor array writes select the correct shader elements", "[rhi][resource][descriptor_array]")
{
    DeviceFixture                    fixture;
    DescriptorWriteTrace             trace;
    Device&                          device = fixture.device;
    constexpr std::array<uint8_t, 3> uniformR{32, 96, 160};
    constexpr std::array<uint8_t, 3> textureG{48, 112, 208};
    const VkDeviceSize alignment = fixture.context->GetPhysicalDeviceProperties().limits.minUniformBufferOffsetAlignment;
    const std::array<VkDeviceSize, 3>     offsets{0, alignment, 0};
    std::array<BufferHandle, 3>           buffers;
    std::array<ImageHandle, 3>            textures;
    std::array<std::array<uint8_t, 4>, 3> texels;
    for(size_t i = 0; i < buffers.size(); ++i)
    {
        buffers[i] = device.CreateBuffer({.size = offsets[i] + 16, .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT});
        REQUIRE(buffers[i]);
        const std::array color{uniformR[i] / 255.0f, 0.0f, 0.0f, 1.0f};
        REQUIRE(buffers[i]->WriteHostData(offsets[i], std::as_bytes(std::span{color})));
        textures[i] = device.CreateImage({
            .format = VK_FORMAT_R8G8B8A8_UNORM,
            .extent = {1, 1},
            .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        });
        REQUIRE(textures[i]);
        texels[i] = {0, textureG[i], 0, 255};
    }

    const auto  staging = device.CreateBuffer({.size = sizeof(texels), .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT});
    const auto* sampler = device.RequestSampler({.minFilter = VK_FILTER_NEAREST, .magFilter = VK_FILTER_NEAREST});
    REQUIRE(staging);
    REQUIRE(sampler);
    REQUIRE(staging->WriteHostData(0, std::as_bytes(std::span{texels})));
    UploadDescriptorTextures(device, *staging, textures);
    constexpr VkImageLayout sampledLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    const auto* layout = device.RequestDescriptorSetLayout(kArrayBindings);
    REQUIRE(layout);
    const std::array layouts{layout};
    const auto*      pipelineLayout = device.RequestPipelineLayout(layouts);
    REQUIRE(pipelineLayout);
    auto set = device.AllocateDescriptorSet(*layout);
    REQUIRE(set);
    CHECK_FALSE(set->HasWrittenBinding(2));
    CHECK_FALSE(set->HasWrittenBinding(3));

    REQUIRE(set->WriteUniformBuffer(2, *buffers[0], offsets[0], 16, 2));
    REQUIRE(set->WriteUniformBuffer(2, *buffers[2], offsets[2], 16, 2));
    CHECK_FALSE(set->HasWrittenBinding(2));
    REQUIRE(set->WriteUniformBuffer(2, *buffers[1], offsets[1], VK_WHOLE_SIZE, 1));
    CHECK(trace.last.set == set->GetSet());
    CHECK(trace.last.binding == 2);
    CHECK(trace.last.element == 1);
    CHECK(trace.last.count == 1);
    CHECK(trace.last.type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
    CHECK(trace.last.buffer.buffer == buffers[1]->GetBuffer());
    CHECK(trace.last.buffer.offset == offsets[1]);
    CHECK(trace.last.buffer.range == 16);
    CHECK_FALSE(set->HasWrittenBinding(2));
    CHECK_FALSE(set->HasWrittenBinding(3));
    REQUIRE(set->WriteUniformBuffer(2, *buffers[0], 0, 16));
    CHECK(set->HasWrittenBinding(2));

    REQUIRE(set->WriteCombinedImageSampler(3, textures[1]->GetView(), *sampler, sampledLayout, 1));
    CHECK(trace.last.set == set->GetSet());
    CHECK(trace.last.binding == 3);
    CHECK(trace.last.element == 1);
    CHECK(trace.last.count == 1);
    CHECK(trace.last.type == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
    CHECK(trace.last.image.imageView == textures[1]->GetView().GetView());
    CHECK(trace.last.image.sampler == sampler->GetSampler());
    CHECK(trace.last.image.imageLayout == sampledLayout);
    REQUIRE(set->WriteCombinedImageSampler(3, textures[0]->GetView(), *sampler, sampledLayout));
    const uint32_t partialWrites = trace.updateCalls;
    CHECK_FALSE(set->WriteUniformBuffer(2, *buffers[0], 0, 16, 3));
    CHECK_FALSE(set->WriteUniformBuffer(2, *buffers[0], 0, 0, 1));
    CHECK_FALSE(set->WriteUniformBuffer(2, *staging, 0, 4, 1));
    CHECK_FALSE(set->WriteUniformBuffer(3, *buffers[0], 0, 16));
    CHECK_FALSE(set->WriteCombinedImageSampler(2, textures[0]->GetView(), *sampler, sampledLayout));
    CHECK_FALSE(set->WriteCombinedImageSampler(3, textures[0]->GetView(), *sampler, sampledLayout, 3));
    CHECK_FALSE(set->WriteCombinedImageSampler(3, textures[2]->GetView(), *sampler, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 2));
    CHECK(trace.updateCalls == partialWrites);
    CHECK(set->HasWrittenBinding(2));
    CHECK_FALSE(set->HasWrittenBinding(3));

    std::vector<uint32_t> vs;
    std::vector<uint32_t> ps;
    REQUIRE(ReadShader("descriptor_arrays_VSMain.vert.spv", vs, SPARK_TEST_ARRAY_SHADER_DIR));
    REQUIRE(ReadShader("descriptor_arrays_PSMain.frag.spv", ps, SPARK_TEST_ARRAY_SHADER_DIR));
    REQUIRE(device.InitOffscreenBackbuffer({96, 24}, VK_FORMAT_R8G8B8A8_UNORM, 2));
    REQUIRE(device.NextFrameContext());
    REQUIRE(device.BeginOffscreenFrame());
    const auto                 pass = device.GetBackbufferRenderPassInfo(BackbufferRenderPassType::ColorOnly);
    const GraphicsPipelineDesc pipelineDesc{
        .vertexSpirv    = vs,
        .fragmentSpirv  = ps,
        .vertexEntry    = "VSMain",
        .fragmentEntry  = "PSMain",
        .pipelineLayout = pipelineLayout,
    };
    auto&          limits = const_cast<VkPhysicalDeviceLimits&>(fixture.context->GetPhysicalDeviceProperties().limits);
    const uint32_t stageLimit       = std::exchange(limits.maxPerStageResources, 6U);
    const auto     rejectedPipeline = device.RequestGraphicsPipeline(pass, pipelineDesc);
    limits.maxPerStageResources     = stageLimit;
    CHECK_FALSE(rejectedPipeline);
    const auto pipeline = device.RequestGraphicsPipeline(pass, pipelineDesc);
    REQUIRE(pipeline);

    auto incomplete = device.AllocateCommandBuffer();
    REQUIRE(incomplete);
    REQUIRE(incomplete->BeginRenderPass(pass));
    incomplete->BindGraphicsPipeline(*pipeline);
    REQUIRE_FALSE(incomplete->HasError());
    incomplete->BindDescriptorSet(0, *set);
    CHECK(incomplete->HasError());
    CHECK(trace.bindCalls == 0);
    CHECK_FALSE(set->IsFrozen());
    incomplete->EndRenderPass();
    incomplete.Reset();

    REQUIRE(set->WriteCombinedImageSampler(3, textures[2]->GetView(), *sampler, sampledLayout, 2));
    CHECK(set->HasWrittenBinding(3));
    const uint32_t completedWrites = trace.updateCalls;
    CHECK_FALSE(set->WriteCombinedImageSampler(3, textures[0]->GetView(), *sampler, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1));
    CHECK(set->HasWrittenBinding(3));
    auto cmd = device.AllocateCommandBuffer();
    REQUIRE(cmd);
    REQUIRE(cmd->BeginRenderPass(pass));
    cmd->BindGraphicsPipeline(*pipeline);
    cmd->BindDescriptorSet(0, *set);
    REQUIRE_FALSE(cmd->HasError());
    CHECK(trace.bindCalls == 1);
    CHECK(set->IsFrozen());
    CHECK_FALSE(set->WriteUniformBuffer(2, *buffers[0], 0, 16, 1));
    CHECK_FALSE(set->WriteCombinedImageSampler(3, textures[0]->GetView(), *sampler, sampledLayout, 1));
    CHECK(trace.updateCalls == completedWrites);
    cmd->Draw(3);
    REQUIRE_FALSE(cmd->HasError());
    cmd->EndRenderPass();
    REQUIRE(device.Submit(cmd));
    CapturedFrame capture;
    if(!device.EndOffscreenFrame(&capture))
    {
        device.WaitIdle();
        FAIL("Could not read back the descriptor array draw.");
    }
    device.ShutdownOffscreenBackbuffer();
    REQUIRE(capture.format == VK_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(capture.width == 96);
    REQUIRE(capture.height == 24);
    REQUIRE(capture.rowPitch >= capture.width * 4);
    REQUIRE(capture.bytes.size() >= capture.rowPitch * capture.height);
    for(size_t i = 0; i < uniformR.size(); ++i)
    {
        const size_t pixel = 12 * capture.rowPitch + (16 + 32 * i) * 4;
        CHECK(std::to_integer<uint8_t>(capture.bytes[pixel]) == uniformR[i]);
        CHECK(std::to_integer<uint8_t>(capture.bytes[pixel + 1]) == textureG[i]);
    }
}

TEST_CASE("RHI five descriptor types share a layout with independent pool budgets", "[rhi][resource][descriptor_array]")
{
    DeviceFixture       fixture;
    auto&               device = fixture.device;
    DescriptorPoolTrace pools;
    pools.Install();
    DescriptorWriteTrace trace;

    for(auto binding : kFiveBindings)
    {
        const auto* array = device.RequestDescriptorSetLayout(std::span{&binding, 1});
        REQUIRE(array);
        CHECK(device.RequestDescriptorSetLayout(std::span{&binding, 1}) == array);
        binding.descriptorCount = 1;
        const auto* scalar      = device.RequestDescriptorSetLayout(std::span{&binding, 1});
        REQUIRE(scalar);
        CHECK(scalar != array);
        binding.descriptorCount = 0;
        CHECK_FALSE(device.RequestDescriptorSetLayout(std::span{&binding, 1}));
        const auto queries      = trace.supportQueries;
        binding.descriptorCount = std::numeric_limits<uint32_t>::max();
        CHECK_FALSE(device.RequestDescriptorSetLayout(std::span{&binding, 1}));
        binding.descriptorCount /= 16;
        std::array overflow{binding, binding};
        ++overflow[1].binding;
        CHECK_FALSE(device.RequestDescriptorSetLayout(overflow));
        CHECK(trace.supportQueries == queries);
        binding.descriptorCount = 2;
        binding.stageFlags      = 0;
        CHECK_FALSE(device.RequestDescriptorSetLayout(std::span{&binding, 1}));
        binding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        CHECK((device.RequestDescriptorSetLayout(std::span{&binding, 1}) != nullptr)
              == (binding.descriptorType != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER));
        binding.stageFlags |= VK_SHADER_STAGE_FRAGMENT_BIT;
        CHECK(device.RequestDescriptorSetLayout(std::span{&binding, 1}));
    }

    auto bindings               = kFiveBindings;
    bindings[0].descriptorCount = 1;
    bindings[2].descriptorCount = 3;
    bindings[3].descriptorCount = 4;
    const auto* layout          = device.RequestDescriptorSetLayout(bindings);
    REQUIRE(layout);
    auto separateStorage            = bindings[1];
    separateStorage.binding         = 63;
    separateStorage.descriptorCount = 1;
    --bindings[1].descriptorCount;
    auto split = std::vector<VkDescriptorSetLayoutBinding>(bindings.begin(), bindings.end());
    split.push_back(separateStorage);
    const auto* splitLayout = device.RequestDescriptorSetLayout(split);
    REQUIRE(splitLayout);
    const std::array layouts{layout};
    auto&      limits     = const_cast<VkPhysicalDeviceLimits&>(fixture.context->GetPhysicalDeviceProperties().limits);
    const auto checkLimit = [&](uint32_t VkPhysicalDeviceLimits::* field, uint32_t count) {
        const auto  original = std::exchange(limits.*field, count - 1);
        const auto* rejected = device.RequestPipelineLayout(layouts);
        limits.*field        = count;
        const auto* accepted = device.RequestPipelineLayout(layouts);
        limits.*field        = original;
        CHECK_FALSE(rejected);
        CHECK(accepted);
    };
    checkLimit(&VkPhysicalDeviceLimits::maxDescriptorSetStorageBuffers, 2);
    checkLimit(&VkPhysicalDeviceLimits::maxPerStageDescriptorStorageBuffers, 2);
    checkLimit(&VkPhysicalDeviceLimits::maxDescriptorSetSampledImages, 7);
    checkLimit(&VkPhysicalDeviceLimits::maxPerStageDescriptorSampledImages, 7);
    checkLimit(&VkPhysicalDeviceLimits::maxDescriptorSetSamplers, 5);
    checkLimit(&VkPhysicalDeviceLimits::maxPerStageDescriptorSamplers, 5);

    std::array<DescriptorSetHandle, 17> sets;
    for(auto& set : sets)
    {
        set = device.AllocateDescriptorSet(*splitLayout);
        REQUIRE(set);
    }
    REQUIRE(pools.created.size() == 2);
    for(const auto& pool : pools.created)
    {
        CHECK(pool.maxSets == 16);
        CHECK(pool.poolSizeCount == 5);
        CHECK(pool.uniformBuffers == 16);
        CHECK(pool.storageBuffers == 32);
        CHECK(pool.imageSamplers == 48);
        CHECK(pool.sampledImages == 64);
        CHECK(pool.samplers == 32);
    }
    CHECK(pools.allocatedFrom.back() == pools.created[1].pool);
    const auto* sampler = device.RequestSampler({});
    REQUIRE(sampler);
    REQUIRE(sets.front()->WriteSampler(4, *sampler));
    REQUIRE(sets.front()->WriteSampler(4, *sampler, 1));
    CHECK(sets.front()->HasWrittenBinding(4));
    CHECK_FALSE(sets.back()->HasWrittenBinding(4));
    sets.front().Reset();
    sets.front() = device.AllocateDescriptorSet(*splitLayout);
    REQUIRE(sets.front());
    CHECK_FALSE(sets.front()->HasWrittenBinding(4));
    CHECK(pools.allocatedFrom.back() == pools.created[0].pool);
    CHECK(pools.created.size() == 2);
    sets = {};

    const auto* samplerLayout = device.RequestDescriptorSetLayout(std::span{&kFiveBindings.back(), 1});
    REQUIRE(samplerLayout);
    const auto samplerSet = device.AllocateDescriptorSet(*samplerLayout);
    REQUIRE(samplerSet);
    REQUIRE(pools.created.size() == 3);
    CHECK(pools.created.back().poolSizeCount == 1);
    CHECK(pools.created.back().samplers == 32);
}

TEST_CASE("RHI draws with arrays of all five descriptor types", "[rhi][resource][descriptor_array]")
{
    DeviceFixture                                   fixture;
    auto&                                           device = fixture.device;
    DescriptorWriteTrace                            trace;
    constexpr std::array<std::array<uint8_t, 4>, 2> expected{{{31, 63, 95, 127}, {47, 79, 111, 143}}};
    constexpr std::array<std::array<uint8_t, 4>, 4> texels{{
        {0, 0, 95, 255},
        {0, 0, 111, 255},
        {127, 0, 0, 255},
        {143, 0, 0, 255},
    }};
    auto& limits = const_cast<VkPhysicalDeviceLimits&>(fixture.context->GetPhysicalDeviceProperties().limits);
    const VkDeviceSize          stride = std::max<VkDeviceSize>(16, limits.minStorageBufferOffsetAlignment);
    std::array<BufferHandle, 2> uniforms;
    const auto storage = device.CreateBuffer({.size = stride + 16, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT});
    REQUIRE(storage);
    for(size_t i = 0; i < uniforms.size(); ++i)
    {
        uniforms[i] = device.CreateBuffer({.size = 16, .usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT});
        REQUIRE(uniforms[i]);
        const std::array uniformValue{expected[i][0] / 255.0f, 0.0f, 0.0f, 0.0f};
        const std::array storageValue{0.0f, expected[i][1] / 255.0f, 0.0f, 0.0f};
        REQUIRE(uniforms[i]->WriteHostData(0, std::as_bytes(std::span{uniformValue})));
        REQUIRE(storage->WriteHostData(stride * i, std::as_bytes(std::span{storageValue})));
    }
    std::array<ImageHandle, 4> textures;
    for(auto& texture : textures)
    {
        texture = device.CreateImage({.format = VK_FORMAT_R8G8B8A8_UNORM,
                                      .extent = {1, 1},
                                      .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT});
        REQUIRE(texture);
    }
    const std::array samplers{device.RequestSampler({}),
                              device.RequestSampler({.minFilter = VK_FILTER_LINEAR, .magFilter = VK_FILTER_LINEAR})};
    const auto       staging = device.CreateBuffer({.size = sizeof(texels), .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT});
    REQUIRE(samplers[0]);
    REQUIRE(samplers[1]);
    REQUIRE(staging);
    REQUIRE(staging->WriteHostData(0, std::as_bytes(std::span{texels})));
    UploadDescriptorTextures(device, *staging, textures);

    constexpr auto sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    {
        auto scalarBindings = kFiveBindings;
        for(auto& binding : scalarBindings)
            binding.descriptorCount = 1;
        const auto* scalarLayout = device.RequestDescriptorSetLayout(scalarBindings);
        REQUIRE(scalarLayout);
        auto scalar = device.AllocateDescriptorSet(*scalarLayout);
        REQUIRE(scalar);
        CHECK(scalar->WriteStorageBuffer(1, *storage, 0, 16));
        CHECK(scalar->WriteStorageBuffer(1, *storage, 0, 16, 0));
        CHECK_FALSE(scalar->WriteStorageBuffer(1, *storage, 0, 16, 1));
        CHECK(scalar->WriteSampledImage(3, textures[0]->GetView(), sampled));
        CHECK(scalar->WriteSampledImage(3, textures[0]->GetView(), sampled, 0));
        CHECK_FALSE(scalar->WriteSampledImage(3, textures[0]->GetView(), sampled, 1));
        CHECK(scalar->WriteSampler(4, *samplers[0]));
        CHECK(scalar->WriteSampler(4, *samplers[0], 0));
        CHECK_FALSE(scalar->WriteSampler(4, *samplers[0], 1));
    }

    const auto* layout = device.RequestDescriptorSetLayout(kFiveBindings);
    REQUIRE(layout);
    const std::array layouts{layout};
    const auto*      pipelineLayout = device.RequestPipelineLayout(layouts);
    REQUIRE(pipelineLayout);
    auto set = device.AllocateDescriptorSet(*layout);
    REQUIRE(set);
    const auto write = [&](uint32_t binding, uint32_t element) {
        switch(binding)
        {
            case 0:
                return set->WriteUniformBuffer(0, *uniforms[element], 0, 16, element);
            case 1:
                return set->WriteStorageBuffer(1, *storage, stride * element, element == 0 ? 16 : VK_WHOLE_SIZE, element);
            case 2:
                return set->WriteCombinedImageSampler(2, textures[element]->GetView(), *samplers[element], sampled, element);
            case 3:
                return set->WriteSampledImage(3, textures[2 + element]->GetView(), sampled, element);
            case 4:
                return set->WriteSampler(4, *samplers[element], element);
        }
        return false;
    };
    for(uint32_t binding = 0; binding < kFiveBindings.size(); ++binding)
    {
        REQUIRE(write(binding, 1));
        REQUIRE(write(binding, 1));
        CHECK_FALSE(set->HasWrittenBinding(binding));
        CHECK(trace.last.set == set->GetSet());
        CHECK(trace.last.binding == binding);
        CHECK(trace.last.element == 1);
        CHECK(trace.last.count == 1);
        CHECK(trace.last.type == kFiveBindings[binding].descriptorType);
        if(binding < 4)
        {
            REQUIRE(write(binding, 0));
            CHECK(set->HasWrittenBinding(binding));
        }
    }
    CHECK(trace.last.image.sampler == samplers[1]->GetSampler());
    CHECK(trace.last.image.imageView == VK_NULL_HANDLE);
    CHECK(trace.last.image.imageLayout == VK_IMAGE_LAYOUT_UNDEFINED);
    REQUIRE(write(1, 1));
    CHECK(trace.last.buffer.buffer == storage->GetBuffer());
    CHECK(trace.last.buffer.offset == stride);
    CHECK(trace.last.buffer.range == 16);
    REQUIRE(write(3, 1));
    CHECK(trace.last.image.imageView == textures[3]->GetView().GetView());
    CHECK(trace.last.image.sampler == VK_NULL_HANDLE);
    CHECK(trace.last.image.imageLayout == sampled);

    const auto nonSampled = CreateColorAttachment(device);
    REQUIRE(nonSampled);
    Device other;
    REQUIRE(other.SetContext(*fixture.context));
    const auto  foreignStorage = other.CreateBuffer({.size = 16, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT});
    const auto* foreignSampler = other.RequestSampler({});
    REQUIRE(foreignStorage);
    REQUIRE(foreignSampler);
    const auto beforeInvalid = trace.updateCalls;
    CHECK_FALSE(set->WriteUniformBuffer(0, *uniforms[0], 0, 16, 2));
    CHECK_FALSE(set->WriteStorageBuffer(1, *storage, 0, 16, UINT32_MAX));
    CHECK_FALSE(set->WriteStorageBuffer(1, *uniforms[0], 0, 16));
    CHECK_FALSE(set->WriteStorageBuffer(1, *foreignStorage, 0, 16));
    CHECK_FALSE(set->WriteStorageBuffer(1, *storage, stride + 16, 16));
    CHECK_FALSE(set->WriteStorageBuffer(1, *storage, stride, 0));
    CHECK_FALSE(set->WriteStorageBuffer(1, *storage, stride, 17));
    if(limits.minStorageBufferOffsetAlignment > 1)
        CHECK_FALSE(set->WriteStorageBuffer(1, *storage, 1, 16));
    const auto maxRange          = std::exchange(limits.maxStorageBufferRange, 15U);
    const bool oversizedRange    = set->WriteStorageBuffer(1, *storage, stride, VK_WHOLE_SIZE);
    limits.maxStorageBufferRange = maxRange;
    CHECK_FALSE(oversizedRange);
    CHECK_FALSE(set->WriteCombinedImageSampler(3, textures[0]->GetView(), *samplers[0], sampled));
    CHECK_FALSE(set->WriteCombinedImageSampler(2, textures[0]->GetView(), *samplers[0], sampled, 2));
    CHECK_FALSE(set->WriteSampledImage(2, textures[0]->GetView(), sampled));
    CHECK_FALSE(set->WriteSampledImage(3, textures[0]->GetView(), sampled, 2));
    CHECK_FALSE(set->WriteSampledImage(3, nonSampled->GetView(), sampled));
    CHECK_FALSE(set->WriteSampledImage(3, textures[0]->GetView(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL));
    CHECK_FALSE(set->WriteSampler(3, *samplers[0]));
    CHECK_FALSE(set->WriteSampler(4, *foreignSampler));
    CHECK_FALSE(set->WriteSampler(4, *samplers[0], 2));
    CHECK(trace.updateCalls == beforeInvalid);
    CHECK(set->HasWrittenBinding(1));
    CHECK(set->HasWrittenBinding(3));
    CHECK_FALSE(set->HasWrittenBinding(4));

    std::vector<uint32_t> vs;
    std::vector<uint32_t> ps;
    REQUIRE(ReadShader("five_descriptors_VSMain.vert.spv", vs, SPARK_TEST_ARRAY_SHADER_DIR));
    REQUIRE(ReadShader("five_descriptors_PSMain.frag.spv", ps, SPARK_TEST_ARRAY_SHADER_DIR));
    REQUIRE(device.InitOffscreenBackbuffer({96, 24}, VK_FORMAT_R8G8B8A8_UNORM, 2));
    REQUIRE(device.NextFrameContext());
    REQUIRE(device.BeginOffscreenFrame());
    const auto                 pass = device.GetBackbufferRenderPassInfo(BackbufferRenderPassType::ColorOnly);
    const GraphicsPipelineDesc desc{
        .vertexSpirv    = vs,
        .fragmentSpirv  = ps,
        .vertexEntry    = "VSMain",
        .fragmentEntry  = "PSMain",
        .pipelineLayout = pipelineLayout,
    };
    const auto stageLimit       = std::exchange(limits.maxPerStageResources, 8U);
    const auto rejected         = device.RequestGraphicsPipeline(pass, desc);
    limits.maxPerStageResources = 9;
    const auto pipeline         = device.RequestGraphicsPipeline(pass, desc);
    limits.maxPerStageResources = stageLimit;
    CHECK_FALSE(rejected);
    REQUIRE(pipeline);

    auto partial = device.AllocateCommandBuffer();
    REQUIRE(partial);
    REQUIRE(partial->BeginRenderPass(pass));
    partial->BindGraphicsPipeline(*pipeline);
    REQUIRE_FALSE(partial->HasError());
    partial->BindDescriptorSet(0, *set);
    CHECK(partial->HasError());
    CHECK(trace.bindCalls == 0);
    CHECK_FALSE(set->IsFrozen());
    partial->EndRenderPass();
    partial.Reset();
    REQUIRE(set->WriteSampler(4, *samplers[0]));
    CHECK(trace.last.binding == 4);
    CHECK(trace.last.element == 0);
    CHECK(trace.last.image.sampler == samplers[0]->GetSampler());

    auto draw = device.AllocateCommandBuffer();
    REQUIRE(draw);
    REQUIRE(draw->BeginRenderPass(pass));
    draw->BindGraphicsPipeline(*pipeline);
    draw->BindDescriptorSet(0, *set);
    REQUIRE_FALSE(draw->HasError());
    CHECK(set->IsFrozen());
    const auto completedWrites = trace.updateCalls;
    for(uint32_t binding = 0; binding < kFiveBindings.size(); ++binding)
        CHECK_FALSE(write(binding, 0));
    CHECK(trace.updateCalls == completedWrites);
    draw->Draw(3);
    REQUIRE_FALSE(draw->HasError());
    draw->EndRenderPass();
    REQUIRE(device.Submit(draw));
    CapturedFrame capture;
    if(!device.EndOffscreenFrame(&capture))
    {
        device.WaitIdle();
        FAIL("Could not read back the five-descriptor draw.");
    }
    device.ShutdownOffscreenBackbuffer();
    REQUIRE(capture.format == VK_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(capture.width == 96);
    REQUIRE(capture.height == 24);
    REQUIRE(capture.rowPitch >= 96 * 4);
    REQUIRE(capture.bytes.size() >= 24 * capture.rowPitch);
    for(size_t i = 0; i < expected.size(); ++i)
    {
        const size_t           pixel = 12 * capture.rowPitch + (24 + 48 * i) * 4;
        std::array<uint8_t, 4> rgba{};
        for(size_t channel = 0; channel < rgba.size(); ++channel)
            rgba[channel] = std::to_integer<uint8_t>(capture.bytes[pixel + channel]);
        CHECK(rgba == expected[i]);
    }
}

namespace {

constexpr VkDescriptorSetLayoutBinding kFragmentUniform{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
constexpr VkDescriptorSetLayoutBinding kFragmentStorage{0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};

struct ScopedDescriptorLimit
{
    ScopedDescriptorLimit(uint32_t& limit, uint32_t value)
        : limit(limit)
        , previous(limit)
    {
        REQUIRE(value <= previous);
        limit = value;
    }

    ~ScopedDescriptorLimit() { limit = previous; }

    uint32_t& limit;
    uint32_t  previous;
};

// Owns resources until all submitted uses have finished, including on early test exit.
struct MultipleSetFrame : DeviceFixture
{
    ~MultipleSetFrame()
    {
        if(!initialized)
            return;
        if(frameStarted && !finished)
            CHECK(device.EndOffscreenFrame());
        device.ShutdownOffscreenBackbuffer();
    }

    void Begin()
    {
        REQUIRE(ReadShader("multiple_sets_VSMain.vert.spv", vertex, SPARK_TEST_ARRAY_SHADER_DIR));
        REQUIRE(ReadShader("multiple_sets_PSMain.frag.spv", fragment, SPARK_TEST_ARRAY_SHADER_DIR));
        initialized = device.InitOffscreenBackbuffer({96, 24}, VK_FORMAT_R8G8B8A8_UNORM, 2);
        REQUIRE(initialized);
        REQUIRE(device.NextFrameContext());
        frameStarted = device.BeginOffscreenFrame();
        REQUIRE(frameStarted);
        pass = device.GetBackbufferRenderPassInfo(BackbufferRenderPassType::ColorOnly);
    }

    GraphicsPipelineHandle RequestPipeline(const PipelineLayout* layout, VkFrontFace frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE)
    {
        return device.RequestGraphicsPipeline(pass, {
                                                        .vertexSpirv    = vertex,
                                                        .fragmentSpirv  = fragment,
                                                        .vertexEntry    = "VSMain",
                                                        .fragmentEntry  = "PSMain",
                                                        .frontFace      = frontFace,
                                                        .pipelineLayout = layout,
                                                    });
    }

    const Buffer& MakeBuffer(VkBufferUsageFlags usage, std::span<const std::byte> bytes)
    {
        auto buffer = device.CreateBuffer({.size = bytes.size(), .usage = usage, .memoryType = BufferMemoryType::HostVisible});
        REQUIRE(buffer);
        REQUIRE(buffer->WriteHostData(0, bytes));
        return *buffers.emplace_back(std::move(buffer));
    }

    DescriptorSet& MakeSet(const DescriptorSetLayout& layout)
    {
        auto set = device.AllocateDescriptorSet(layout);
        REQUIRE(set);
        return *sets.emplace_back(std::move(set));
    }

    CommandBufferHandle BeginDraw(const GraphicsPipeline& pipeline)
    {
        auto cmd = device.AllocateCommandBuffer();
        REQUIRE(cmd);
        REQUIRE(cmd->BeginRenderPass(pass));
        cmd->BindGraphicsPipeline(pipeline);
        REQUIRE_FALSE(cmd->HasError());
        return cmd;
    }

    void Finish(CapturedFrame* capture = nullptr)
    {
        finished = device.EndOffscreenFrame(capture);
        REQUIRE(finished);
    }

    RenderPassInfo                   pass;
    std::vector<uint32_t>            vertex;
    std::vector<uint32_t>            fragment;
    std::vector<BufferHandle>        buffers;
    std::vector<DescriptorSetHandle> sets;
    bool                             initialized  = false;
    bool                             frameStarted = false;
    bool                             finished     = false;
};

}  // namespace

TEST_CASE("RHI pipeline layouts count and compare multiple descriptor sets", "[rhi][resource][multiple_sets]")
{
    DeviceFixture fixture;
    DeviceFixture foreign;
    auto&         device         = fixture.device;
    const auto*   uniform        = device.RequestDescriptorSetLayout(std::span{&kFragmentUniform, 1});
    const auto*   storage        = device.RequestDescriptorSetLayout(std::span{&kFragmentStorage, 1});
    const auto*   texture        = device.RequestDescriptorSetLayout(kTextureBindings);
    const auto*   foreignUniform = foreign.device.RequestDescriptorSetLayout(std::span{&kFragmentUniform, 1});
    REQUIRE(uniform);
    REQUIRE(storage);
    REQUIRE(texture);
    REQUIRE(foreignUniform);

    const std::array repeated{uniform, uniform, uniform, uniform, uniform};
    for(uint32_t count = 0; count <= MaxDescriptorSetCount; ++count)
    {
        CAPTURE(count);
        const auto* layout = device.RequestPipelineLayout(std::span{repeated}.first(count));
        REQUIRE(layout);
        CHECK(layout->GetDescriptorSetCount() == count);
        CHECK(layout->GetDescriptorSetLayout(count) == nullptr);
        CHECK(layout->GetDescriptorSetLayout((std::numeric_limits<uint32_t>::max)()) == nullptr);
    }
    CHECK_FALSE(device.RequestPipelineLayout(repeated));
    const std::array<const DescriptorSetLayout*, 3> withNull{uniform, nullptr, storage};
    CHECK_FALSE(device.RequestPipelineLayout(withNull));
    CHECK_FALSE(device.RequestPipelineLayout(std::array{uniform, foreignUniform}));

    const auto* prefix   = device.RequestPipelineLayout(std::array{uniform, storage});
    const auto* original = device.RequestPipelineLayout(std::array{uniform, storage, texture});
    const auto* reversed = device.RequestPipelineLayout(std::array{storage, uniform});
    REQUIRE(prefix);
    REQUIRE(original);
    REQUIRE(reversed);
    CHECK(prefix == device.RequestPipelineLayout(std::array{uniform, storage}));
    CHECK(prefix != reversed);
    CHECK(prefix != original);

    auto& limits = const_cast<VkPhysicalDeviceLimits&>(fixture.context->GetPhysicalDeviceProperties().limits);
    {
        const ScopedDescriptorLimit reduced(limits.maxBoundDescriptorSets, 2);
        CHECK(device.RequestPipelineLayout(std::array{uniform, storage}) == prefix);
        CHECK_FALSE(device.RequestPipelineLayout(std::array{uniform, storage, texture}));
    }
    for(auto limit : {&VkPhysicalDeviceLimits::maxDescriptorSetUniformBuffers, &VkPhysicalDeviceLimits::maxPerStageDescriptorUniformBuffers})
    {
        const ScopedDescriptorLimit reduced(limits.*limit, 1);
        CHECK(device.RequestPipelineLayout(std::span{repeated}.first(1)));
        CHECK_FALSE(device.RequestPipelineLayout(std::span{repeated}.first(2)));
    }

    const auto checkPrefix = [](const PipelineLayout* lhs, const PipelineLayout* rhs, uint32_t expected) {
        REQUIRE(lhs);
        REQUIRE(rhs);
        CHECK(lhs->GetCompatibleSetCount(*rhs) == expected);
        CHECK(rhs->GetCompatibleSetCount(*lhs) == expected);
    };
    const auto* empty = device.RequestPipelineLayout({});
    checkPrefix(empty, empty, 0);
    checkPrefix(empty, original, 0);
    checkPrefix(original, original, 3);
    checkPrefix(original, prefix, 2);
    checkPrefix(original, device.RequestPipelineLayout(std::array{uniform, storage, uniform}), 2);
    checkPrefix(original, device.RequestPipelineLayout(std::array{uniform, uniform, texture}), 1);
    checkPrefix(original, device.RequestPipelineLayout(std::array{storage, storage, texture}), 0);
    checkPrefix(device.RequestPipelineLayout(std::array{uniform}),
                foreign.device.RequestPipelineLayout(std::array{foreignUniform}), 0);

    const std::array ranges{VkPushConstantRange{VK_SHADER_STAGE_VERTEX_BIT, 0, 4},
                            VkPushConstantRange{VK_SHADER_STAGE_FRAGMENT_BIT, 4, 4}};
    const std::array ordered{uniform, storage, texture};
    const auto*      withRanges = device.RequestPipelineLayout(ordered, ranges);
    checkPrefix(original, withRanges, 0);
    checkPrefix(withRanges, device.RequestPipelineLayout(std::array{uniform, storage}, std::array{ranges[1], ranges[0]}), 2);
    const std::array baseRange{ranges[0]};
    const auto*      singleRange = device.RequestPipelineLayout(ordered, baseRange);
    for(const auto changed :
        {VkPushConstantRange{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 4}, VkPushConstantRange{VK_SHADER_STAGE_VERTEX_BIT, 4, 4},
         VkPushConstantRange{VK_SHADER_STAGE_VERTEX_BIT, 0, 8}})
        checkPrefix(singleRange, device.RequestPipelineLayout(ordered, std::array{changed}), 0);
}

TEST_CASE("RHI draws with three sets and replaces only the material", "[rhi][resource][multiple_sets]")
{
    MultipleSetFrame     frame;
    DescriptorWriteTrace trace;
    frame.Begin();
    auto&       device  = frame.device;
    const auto* uniform = device.RequestDescriptorSetLayout(std::span{&kFragmentUniform, 1});
    const auto* storage = device.RequestDescriptorSetLayout(std::span{&kFragmentStorage, 1});
    REQUIRE(uniform);
    REQUIRE(storage);
    const auto* layout = device.RequestPipelineLayout(std::array{uniform, uniform, storage});
    REQUIRE(layout);
    auto& limits = const_cast<VkPhysicalDeviceLimits&>(frame.context->GetPhysicalDeviceProperties().limits);
    GraphicsPipelineHandle pipeline;
    {
        const ScopedDescriptorLimit reduced(limits.maxPerStageResources, 4);
        pipeline = frame.RequestPipeline(layout);
        REQUIRE(pipeline);
    }
    {
        const ScopedDescriptorLimit reduced(limits.maxPerStageResources, 3);
        CHECK_FALSE(frame.RequestPipeline(layout));
    }

    constexpr std::array values{
        std::array{31 / 255.0F, 0.0F, 0.0F, 0.0F},
        std::array{0.0F, 63 / 255.0F, 0.0F, 0.0F},
        std::array{0.0F, 159 / 255.0F, 0.0F, 0.0F},
        std::array{0.0F, 0.0F, 95 / 255.0F, 0.0F},
    };
    std::array<DescriptorSet*, values.size()> sets;
    for(size_t i = 0; i < values.size(); ++i)
    {
        const bool isStorage = i == 3;
        const auto& buffer = frame.MakeBuffer(isStorage ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                              std::as_bytes(std::span{values[i]}));
        auto& set = frame.MakeSet(isStorage ? *storage : *uniform);
        if(isStorage)
            REQUIRE(set.WriteStorageBuffer(0, buffer, 0, sizeof(values[i])));
        else
            REQUIRE(set.WriteUniformBuffer(0, buffer, 0, sizeof(values[i])));
        sets[i] = &set;
    }

    auto cmd = frame.BeginDraw(*pipeline);
    cmd->BindDescriptorSet(0, *sets[0]);
    cmd->BindDescriptorSet(2, *sets[3]);
    cmd->BindDescriptorSet(1, *sets[1]);
    REQUIRE_FALSE(cmd->HasError());
    CHECK(sets[1]->IsFrozen());
    CHECK_FALSE(sets[2]->IsFrozen());
    cmd->SetViewportAndScissor({{0, 0}, {48, 24}});
    cmd->Draw(3);
    cmd->BindDescriptorSet(1, *sets[2]);
    REQUIRE_FALSE(cmd->HasError());
    CHECK(sets[1]->IsFrozen());
    CHECK(sets[2]->IsFrozen());
    const auto writes = trace.updateCalls;
    CHECK_FALSE(sets[1]->WriteUniformBuffer(0, *frame.buffers[1], 0, sizeof(values[1])));
    CHECK_FALSE(sets[2]->WriteUniformBuffer(0, *frame.buffers[2], 0, sizeof(values[2])));
    CHECK(trace.updateCalls == writes);
    cmd->SetViewportAndScissor({{48, 0}, {48, 24}});
    cmd->Draw(3);
    REQUIRE_FALSE(cmd->HasError());
    cmd->EndRenderPass();
    REQUIRE(device.Submit(cmd));
    CapturedFrame capture;
    frame.Finish(&capture);

    REQUIRE(trace.binds.size() == 4);
    constexpr std::array expectedSlots{0U, 2U, 1U, 1U};
    const std::array     expectedSets{sets[0], sets[3], sets[1], sets[2]};
    for(size_t i = 0; i < expectedSlots.size(); ++i)
    {
        CAPTURE(i);
        const auto& bind = trace.binds[i];
        CHECK(bind.bindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS);
        CHECK(bind.layout == layout->GetLayout());
        CHECK(bind.firstSet == expectedSlots[i]);
        CHECK(bind.setCount == 1);
        CHECK(bind.firstDescriptorSet == expectedSets[i]->GetSet());
        CHECK(bind.offsetCount == 0);
    }

    REQUIRE(capture.format == VK_FORMAT_R8G8B8A8_UNORM);
    REQUIRE(capture.width == 96);
    REQUIRE(capture.height == 24);
    REQUIRE(capture.rowPitch >= 384);
    REQUIRE(capture.bytes.size() >= size_t(capture.rowPitch) * 24);
    const auto pixel = [&](size_t x) {
        const size_t offset = 12 * size_t(capture.rowPitch) + 4 * x;
        return std::array{std::to_integer<uint8_t>(capture.bytes[offset]), std::to_integer<uint8_t>(capture.bytes[offset + 1]),
                          std::to_integer<uint8_t>(capture.bytes[offset + 2]),
                          std::to_integer<uint8_t>(capture.bytes[offset + 3])};
    };
    CHECK(pixel(24) == (std::array<uint8_t, 4>{31, 63, 95, 255}));
    CHECK(pixel(72) == (std::array<uint8_t, 4>{31, 159, 95, 255}));
}

TEST_CASE("RHI rejects invalid multi-set bindings and incomplete draws", "[rhi][resource][multiple_sets]")
{
    DeviceFixture foreign;
    const auto*   foreignLayout = foreign.device.RequestDescriptorSetLayout(std::span{&kFragmentUniform, 1});
    REQUIRE(foreignLayout);
    auto foreignSet = foreign.device.AllocateDescriptorSet(*foreignLayout);
    REQUIRE(foreignSet);

    MultipleSetFrame     frame;
    DescriptorWriteTrace trace;
    frame.Begin();
    auto&       device           = frame.device;
    const auto* uniform          = device.RequestDescriptorSetLayout(std::span{&kFragmentUniform, 1});
    auto        storageArray     = kFragmentStorage;
    storageArray.descriptorCount = 2;
    const auto* storage          = device.RequestDescriptorSetLayout(std::span{&storageArray, 1});
    REQUIRE(uniform);
    REQUIRE(storage);
    const auto* layout = device.RequestPipelineLayout(std::array{uniform, uniform, storage, uniform});
    REQUIRE(layout);
    const auto pipeline = frame.RequestPipeline(layout);
    REQUIRE(pipeline);

    const std::array<float, 4> value{};
    const auto& data       = frame.MakeBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                              std::as_bytes(std::span{value}));
    auto&       uniformSet = frame.MakeSet(*uniform);
    auto&       storageSet = frame.MakeSet(*storage);
    REQUIRE(uniformSet.WriteUniformBuffer(0, data, 0, sizeof(value)));
    REQUIRE(storageSet.WriteStorageBuffer(0, data, 0, sizeof(value), 1));

    const auto rejectBind = [&](CommandBufferHandle cmd, uint32_t slot, const DescriptorSet& set) {
        const auto calls  = trace.bindCalls;
        const bool frozen = set.IsFrozen();
        cmd->BindDescriptorSet(slot, set);
        CHECK(cmd->HasError());
        CHECK(trace.bindCalls == calls);
        CHECK(set.IsFrozen() == frozen);
        if(cmd->IsRenderPassOpen())
            cmd->EndRenderPass();
        CHECK_FALSE(device.Submit(cmd));
    };
    auto outsidePass = device.AllocateCommandBuffer();
    REQUIRE(outsidePass);
    rejectBind(std::move(outsidePass), 0, uniformSet);
    auto noPipeline = device.AllocateCommandBuffer();
    REQUIRE(noPipeline);
    REQUIRE(noPipeline->BeginRenderPass(frame.pass));
    rejectBind(std::move(noPipeline), 0, uniformSet);
    rejectBind(frame.BeginDraw(*pipeline), 4, uniformSet);
    rejectBind(frame.BeginDraw(*pipeline), (std::numeric_limits<uint32_t>::max)(), uniformSet);
    rejectBind(frame.BeginDraw(*pipeline), 1, storageSet);
    rejectBind(frame.BeginDraw(*pipeline), 1, *foreignSet);
    rejectBind(frame.BeginDraw(*pipeline), 2, storageSet);
    REQUIRE(storageSet.WriteStorageBuffer(0, data, 0, sizeof(value)));
    auto complete = frame.BeginDraw(*pipeline);
    complete->BindDescriptorSet(2, storageSet);
    complete->BindDescriptorSet(2, storageSet);
    REQUIRE_FALSE(complete->HasError());
    CHECK(storageSet.IsFrozen());
    CHECK_FALSE(storageSet.WriteStorageBuffer(0, data, 0, sizeof(value)));
    complete->EndRenderPass();

    const auto* threeLayout = device.RequestPipelineLayout(std::array{uniform, uniform, storage});
    REQUIRE(threeLayout);
    const auto three = frame.RequestPipeline(threeLayout);
    REQUIRE(three);
    const std::array<uint16_t, 3> indices{0, 1, 2};
    const auto& indexBuffer = frame.MakeBuffer(VK_BUFFER_USAGE_INDEX_BUFFER_BIT, std::as_bytes(std::span{indices}));
    const std::array slotSets{&uniformSet, &uniformSet, &storageSet};
    for(uint32_t missing = 0; missing < slotSets.size(); ++missing)
    {
        for(const bool indexed : {false, true})
        {
            CAPTURE(missing, indexed);
            auto cmd = frame.BeginDraw(*three);
            for(uint32_t slot = 0; slot < slotSets.size(); ++slot)
                if(slot != missing)
                    cmd->BindDescriptorSet(slot, *slotSets[slot]);
            REQUIRE_FALSE(cmd->HasError());
            if(indexed)
            {
                cmd->BindIndexBuffer(indexBuffer, 0, VK_INDEX_TYPE_UINT16);
                REQUIRE_FALSE(cmd->HasError());
                cmd->DrawIndexed(3);
            }
            else
                cmd->Draw(3);
            CHECK(cmd->HasError());
            const auto bindsAfterError = trace.bindCalls;
            cmd->BindDescriptorSet(missing, *slotSets[missing]);
            CHECK(trace.bindCalls == bindsAfterError);
            cmd->EndRenderPass();
            CHECK_FALSE(device.Submit(cmd));
        }
    }

    auto reopened = frame.BeginDraw(*three);
    for(uint32_t slot = 0; slot < slotSets.size(); ++slot)
        reopened->BindDescriptorSet(slot, *slotSets[slot]);
    REQUIRE_FALSE(reopened->HasError());
    reopened->EndRenderPass();
    REQUIRE(reopened->BeginRenderPass(frame.pass));
    reopened->BindGraphicsPipeline(*three);
    REQUIRE_FALSE(reopened->HasError());
    reopened->Draw(3);
    CHECK(reopened->HasError());
    reopened->EndRenderPass();
    CHECK_FALSE(device.Submit(reopened));
    CHECK(trace.drawCalls == 0);
    CHECK(trace.indexedDrawCalls == 0);

    REQUIRE(ReadShader("triangle_VSMain.vert.spv", frame.vertex));
    REQUIRE(ReadShader("triangle_PSMain.frag.spv", frame.fragment));
    const auto* oneLayout = device.RequestPipelineLayout(std::array{uniform});
    REQUIRE(oneLayout);
    const auto one = frame.RequestPipeline(oneLayout);
    REQUIRE(one);
    rejectBind(frame.BeginDraw(*one), 1, uniformSet);
    const auto empty = frame.RequestPipeline(nullptr);
    REQUIRE(empty);
    auto noSets = frame.BeginDraw(*empty);
    noSets->Draw(3);
    REQUIRE_FALSE(noSets->HasError());
    noSets->EndRenderPass();
    REQUIRE(device.Submit(noSets));
    frame.Finish();
}

TEST_CASE("RHI preserves only compatible descriptor slots when switching pipelines", "[rhi][resource][multiple_sets]")
{
    MultipleSetFrame     frame;
    DescriptorWriteTrace trace;
    frame.Begin();
    auto& device         = frame.device;
    auto  extraUniform   = kFragmentUniform;
    extraUniform.binding = 1;
    const auto* u        = device.RequestDescriptorSetLayout(std::span{&kFragmentUniform, 1});
    const auto* v        = device.RequestDescriptorSetLayout(std::array{kFragmentUniform, extraUniform});
    const auto* s        = device.RequestDescriptorSetLayout(std::span{&kFragmentStorage, 1});
    REQUIRE(u);
    REQUIRE(v);
    REQUIRE(s);
    const std::array     layouts{u, u, s};
    constexpr std::array pushRange{VkPushConstantRange{VK_SHADER_STAGE_VERTEX_BIT, 0, 4}};
    const auto*          baseLayout     = device.RequestPipelineLayout(layouts);
    const auto*          changedLayout  = device.RequestPipelineLayout(std::array{u, v, s});
    const auto*          pushLayout     = device.RequestPipelineLayout(layouts, pushRange);
    const auto*          extendedLayout = device.RequestPipelineLayout(std::array{u, u, s, u});
    REQUIRE(baseLayout);
    REQUIRE(changedLayout);
    REQUIRE(pushLayout);
    REQUIRE(extendedLayout);
    const auto base       = frame.RequestPipeline(baseLayout);
    const auto changed    = frame.RequestPipeline(changedLayout);
    const auto push       = frame.RequestPipeline(pushLayout);
    const auto extended   = frame.RequestPipeline(extendedLayout);
    const auto sameLayout = frame.RequestPipeline(baseLayout, VK_FRONT_FACE_CLOCKWISE);
    REQUIRE(base);
    REQUIRE(changed);
    REQUIRE(push);
    REQUIRE(extended);
    REQUIRE(sameLayout);
    REQUIRE(base.Get() != sameLayout.Get());
    REQUIRE(base->GetPipelineLayout() == sameLayout->GetPipelineLayout());

    const std::array<float, 4> value{};
    const auto& buffer    = frame.MakeBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                             std::as_bytes(std::span{value}));
    auto&       frameSet  = frame.MakeSet(*u);
    auto&       material  = frame.MakeSet(*u);
    auto&       aux       = frame.MakeSet(*u);
    auto&       alternate = frame.MakeSet(*v);
    auto&       object    = frame.MakeSet(*s);
    for(auto* set : {&frameSet, &material, &aux, &alternate})
        REQUIRE(set->WriteUniformBuffer(0, buffer, 0, sizeof(value)));
    REQUIRE(alternate.WriteUniformBuffer(1, buffer, 0, sizeof(value)));
    REQUIRE(object.WriteStorageBuffer(0, buffer, 0, sizeof(value)));

    const auto bindThree = [&](CommandBuffer& cmd) {
        cmd.BindDescriptorSet(0, frameSet);
        cmd.BindDescriptorSet(1, material);
        cmd.BindDescriptorSet(2, object);
        REQUIRE_FALSE(cmd.HasError());
    };
    const auto rejectDraw = [&](CommandBufferHandle& cmd) {
        const auto calls = trace.drawCalls;
        cmd->Draw(3);
        CHECK(cmd->HasError());
        CHECK(trace.drawCalls == calls);
        cmd->EndRenderPass();
        CHECK_FALSE(device.Submit(cmd));
    };

    SECTION("Changing a middle layout discards the following compatible-by-identity slot")
    {
        auto cmd = frame.BeginDraw(*base);
        bindThree(*cmd);
        cmd->Draw(3);
        cmd->BindGraphicsPipeline(*changed);
        cmd->BindDescriptorSet(1, alternate);
        REQUIRE_FALSE(cmd->HasError());
        rejectDraw(cmd);
    }
    SECTION("The compatible prefix survives while either suffix binding order works")
    {
        auto cmd = frame.BeginDraw(*base);
        bindThree(*cmd);
        cmd->Draw(3);
        cmd->BindGraphicsPipeline(*changed);
        cmd->BindDescriptorSet(1, alternate);
        cmd->BindDescriptorSet(2, object);
        cmd->Draw(3);
        cmd->BindGraphicsPipeline(*base);
        cmd->BindDescriptorSet(2, object);
        cmd->BindDescriptorSet(1, material);
        cmd->Draw(3);
        REQUIRE_FALSE(cmd->HasError());
        REQUIRE(trace.binds.size() == 7);
        CHECK(trace.binds[3].firstSet == 1);
        CHECK(trace.binds[4].firstSet == 2);
        CHECK(trace.binds[5].firstSet == 2);
        CHECK(trace.binds[6].firstSet == 1);
        cmd->EndRenderPass();
        REQUIRE(device.Submit(cmd));
    }
    SECTION("Matching pipeline layouts retain exactly the slots already bound")
    {
        auto partial = frame.BeginDraw(*base);
        partial->BindDescriptorSet(2, object);
        partial->BindGraphicsPipeline(*sameLayout);
        partial->BindDescriptorSet(0, frameSet);
        REQUIRE_FALSE(partial->HasError());
        rejectDraw(partial);

        auto complete = frame.BeginDraw(*base);
        bindThree(*complete);
        const auto calls = trace.bindCalls;
        complete->BindGraphicsPipeline(*sameLayout);
        complete->Draw(3);
        REQUIRE_FALSE(complete->HasError());
        CHECK(trace.bindCalls == calls);
        complete->EndRenderPass();
        REQUIRE(device.Submit(complete));
    }
    SECTION("Changing push constant ranges requires all slots to be rebound")
    {
        auto partial = frame.BeginDraw(*base);
        bindThree(*partial);
        partial->BindGraphicsPipeline(*push);
        REQUIRE_FALSE(partial->HasError());
        rejectDraw(partial);

        auto complete = frame.BeginDraw(*base);
        bindThree(*complete);
        complete->Draw(3);
        complete->BindGraphicsPipeline(*push);
        bindThree(*complete);
        complete->Draw(3);
        REQUIRE_FALSE(complete->HasError());
        complete->EndRenderPass();
        REQUIRE(device.Submit(complete));
    }
    SECTION("Shortening and restoring the layout discards slot three")
    {
        const auto shortenAndRestore = [&](CommandBuffer& cmd) {
            bindThree(cmd);
            cmd.BindDescriptorSet(3, aux);
            REQUIRE_FALSE(cmd.HasError());
            REQUIRE(trace.binds.back().firstSet == 3);
            REQUIRE(trace.binds.back().firstDescriptorSet == aux.GetSet());
            cmd.Draw(3);
            cmd.BindGraphicsPipeline(*base);
            cmd.Draw(3);
            cmd.BindGraphicsPipeline(*extended);
            REQUIRE_FALSE(cmd.HasError());
        };
        auto partial = frame.BeginDraw(*extended);
        shortenAndRestore(*partial);
        rejectDraw(partial);

        auto complete = frame.BeginDraw(*extended);
        shortenAndRestore(*complete);
        complete->BindDescriptorSet(3, aux);
        complete->Draw(3);
        REQUIRE_FALSE(complete->HasError());
        complete->EndRenderPass();
        REQUIRE(device.Submit(complete));
    }
    frame.Finish();
}

TEST_CASE("RHI descriptor pools grow per layout and reuse the first free pool", "[rhi][resource][descriptor_pool]")
{
    DescriptorPoolTrace trace;
    {
        DeviceFixture fixture;
        trace.Install();
        Device&     device = fixture.device;
        const auto* layout = device.RequestDescriptorSetLayout(kUniformBindings);
        REQUIRE(layout);
        REQUIRE(device.RequestDescriptorSetLayout(kUniformBindings) == layout);

        const auto ubo = device.CreateBuffer({
            .size       = 64,
            .usage      = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            .memoryType = BufferMemoryType::HostVisible,
        });
        REQUIRE(ubo);
        std::array<DescriptorSetHandle, 17> sets;
        for(auto& set : sets)
        {
            set = device.AllocateDescriptorSet(*layout);
            REQUIRE(set);
        }
        REQUIRE(trace.created.size() == 2);
        const VkDescriptorPool firstPool  = trace.created[0].pool;
        const VkDescriptorPool secondPool = trace.created[1].pool;
        REQUIRE(firstPool != secondPool);
        REQUIRE(trace.allocatedFrom.size() == sets.size());
        for(size_t i = 0; i < 16; ++i)
            CHECK(trace.allocatedFrom[i] == firstPool);
        CHECK(trace.allocatedFrom.back() == secondPool);
        for(const auto& creation : trace.created)
        {
            CHECK(creation.maxSets == 16);
            CHECK(creation.flags == VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT);
            CHECK(creation.poolSizeCount == 1);
            CHECK(creation.uniformBuffers == 16);
        }

        const std::array materialBindings{
            kTextureBindings[0],
            VkDescriptorSetLayoutBinding{1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            VkDescriptorSetLayoutBinding{2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        };
        const auto* materialLayout = device.RequestDescriptorSetLayout(materialBindings);
        REQUIRE(materialLayout);
        std::array<DescriptorSetHandle, 16> materials;
        for(auto& material : materials)
        {
            material = device.AllocateDescriptorSet(*materialLayout);
            REQUIRE(material);
        }
        REQUIRE(trace.created.size() == 3);
        const auto materialPool = trace.created.back();
        REQUIRE(materialPool.pool != firstPool);
        REQUIRE(materialPool.pool != secondPool);
        CHECK(materialPool.maxSets == 16);
        CHECK(materialPool.poolSizeCount == 1);
        CHECK(materialPool.imageSamplers == 48);
        for(size_t i = sets.size(); i < trace.allocatedFrom.size(); ++i)
            CHECK(trace.allocatedFrom[i] == materialPool.pool);

        std::vector<uint32_t> vertexSpirv;
        std::vector<uint32_t> fragmentSpirv;
        REQUIRE(ReadShader("triangle_VSMain.vert.spv", vertexSpirv));
        REQUIRE(ReadShader("triangle_PSMain.frag.spv", fragmentSpirv));
        const std::array setLayouts{layout};
        const auto*      pipelineLayout = device.RequestPipelineLayout(setLayouts);
        REQUIRE(pipelineLayout);
        REQUIRE(device.InitOffscreenBackbuffer({64, 64}, VK_FORMAT_R8G8B8A8_UNORM, 2));
        REQUIRE(device.NextFrameContext());
        REQUIRE(device.BeginOffscreenFrame());
        const auto pass     = device.GetBackbufferRenderPassInfo(BackbufferRenderPassType::ColorOnly);
        const auto pipeline = device.RequestGraphicsPipeline(pass, {
                                                                       .vertexSpirv    = vertexSpirv,
                                                                       .fragmentSpirv  = fragmentSpirv,
                                                                       .vertexEntry    = "VSMain",
                                                                       .fragmentEntry  = "PSMain",
                                                                       .pipelineLayout = pipelineLayout,
                                                                   });
        REQUIRE(pipeline);
        auto cmd = device.AllocateCommandBuffer();
        REQUIRE(cmd);
        REQUIRE(cmd->BeginRenderPass(pass));
        cmd->BindGraphicsPipeline(*pipeline);
        REQUIRE(sets.front()->WriteUniformBuffer(0, *ubo, 0, 64));
        REQUIRE(sets.back()->WriteUniformBuffer(0, *ubo, 0, 64));
        cmd->BindDescriptorSet(0, *sets.front());
        cmd->Draw(3);
        cmd->BindDescriptorSet(0, *sets.back());
        cmd->Draw(3);
        REQUIRE_FALSE(cmd->HasError());
        cmd->EndRenderPass();
        FenceHandle fence;
        if(!device.Submit(cmd, &fence) || !fence || !fence->WaitFence())
        {
            device.WaitIdle();
            FAIL("Could not complete the descriptor pool draw submission.");
        }
        CHECK(sets.front()->IsFrozen());
        CHECK(sets.back()->IsFrozen());
        device.ShutdownOffscreenBackbuffer();

        auto shared = sets.front();
        sets.front().Reset();
        CHECK(trace.freedFrom.empty());
        shared.Reset();
        REQUIRE(trace.freedFrom.size() == 1);
        CHECK(trace.freedFrom.back() == firstPool);
        sets.front() = device.AllocateDescriptorSet(*layout);
        REQUIRE(sets.front());
        CHECK_FALSE(sets.front()->IsFrozen());
        CHECK_FALSE(sets.front()->HasWrittenBinding(0));
        CHECK(trace.allocatedFrom.back() == firstPool);
        CHECK(trace.created.size() == 3);

        sets.back().Reset();
        CHECK(trace.freedFrom.back() == secondPool);
        sets.back() = device.AllocateDescriptorSet(*layout);
        REQUIRE(sets.back());
        CHECK(trace.allocatedFrom.back() == secondPool);
        CHECK(trace.created.size() == 3);
    }
    REQUIRE(trace.destroyed.size() == 3);
    REQUIRE(trace.created.size() == 3);
    for(const auto& creation : trace.created)
        CHECK(std::count(trace.destroyed.begin(), trace.destroyed.end(), creation.pool) == 1);
}

TEST_CASE("RHI descriptor pool failures preserve allocations and capacity accounting", "[rhi][resource][descriptor_pool]")
{
    DescriptorPoolTrace trace;
    {
        DeviceFixture fixture;
        trace.Install();
        Device&     device = fixture.device;
        const auto* layout = device.RequestDescriptorSetLayout(kUniformBindings);
        REQUIRE(layout);
        std::array<DescriptorSetHandle, 16> sets;
        for(auto& set : sets)
        {
            set = device.AllocateDescriptorSet(*layout);
            REQUIRE(set);
        }
        REQUIRE(trace.created.size() == 1);
        const VkDescriptorPool firstPool = trace.created[0].pool;

        trace.nextCreateResult = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        CHECK_FALSE(device.AllocateDescriptorSet(*layout));
        CHECK(trace.createCalls == 2);
        CHECK(trace.allocatedFrom.size() == sets.size());
        CHECK(trace.destroyed.empty());

        trace.nextAllocateResult = VK_ERROR_OUT_OF_POOL_MEMORY;
        CHECK_FALSE(device.AllocateDescriptorSet(*layout));
        CHECK(trace.createCalls == 3);
        REQUIRE(trace.created.size() == 2);
        REQUIRE(trace.destroyed.size() == 1);
        CHECK(trace.destroyed.back() == trace.created[1].pool);
        CHECK(trace.allocatedFrom.back() == trace.created[1].pool);

        auto extra = device.AllocateDescriptorSet(*layout);
        REQUIRE(extra);
        REQUIRE(trace.created.size() == 3);
        const VkDescriptorPool secondPool = trace.created.back().pool;
        CHECK(trace.allocatedFrom.back() == secondPool);

        sets.front().Reset();
        CHECK(trace.freedFrom.back() == firstPool);
        for(VkResult result : {VK_ERROR_FRAGMENTED_POOL, VK_ERROR_OUT_OF_POOL_MEMORY})
        {
            const size_t before      = trace.allocatedFrom.size();
            trace.nextAllocateResult = result;
            auto skipped             = device.AllocateDescriptorSet(*layout);
            REQUIRE(skipped);
            REQUIRE(trace.allocatedFrom.size() == before + 2);
            CHECK(trace.allocatedFrom[before] == firstPool);
            CHECK(trace.allocatedFrom.back() == secondPool);
        }
        CHECK(trace.createCalls == 4);

        const size_t before      = trace.allocatedFrom.size();
        trace.nextAllocateResult = VK_ERROR_OUT_OF_HOST_MEMORY;
        CHECK_FALSE(device.AllocateDescriptorSet(*layout));
        CHECK(trace.allocatedFrom.size() == before + 1);
        CHECK(trace.allocatedFrom.back() == firstPool);
        CHECK(trace.createCalls == 4);

        sets.front() = device.AllocateDescriptorSet(*layout);
        REQUIRE(sets.front());
        CHECK(trace.allocatedFrom.back() == firstPool);
        trace.nextFreeResult = VK_ERROR_UNKNOWN;
        sets.front().Reset();
        CHECK(trace.freedFrom.back() == firstPool);
        const size_t afterFailedFree = trace.allocatedFrom.size();
        auto         afterFailure    = device.AllocateDescriptorSet(*layout);
        REQUIRE(afterFailure);
        CHECK(trace.allocatedFrom.size() == afterFailedFree + 1);
        CHECK(trace.allocatedFrom.back() == secondPool);
        CHECK(trace.createCalls == 4);
    }
    REQUIRE(trace.destroyed.size() == 3);
    REQUIRE(trace.created.size() == 3);
    CHECK(trace.destroyed[1] == trace.created[0].pool);
    CHECK(trace.destroyed[2] == trace.created[2].pool);
}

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

TEST_CASE("Dynamic storage descriptor bindings validate aligned windows and array elements", "[rhi][resource]")
{
    MultipleSetFrame f;
    f.Begin();
    constexpr VkDescriptorSetLayoutBinding dynamic{3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 2,
                                                   VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    const auto*                            layout = f.device.RequestDescriptorSetLayout(std::span{&dynamic, 1});
    REQUIRE(layout);
    auto& limits = const_cast<VkPhysicalDeviceLimits&>(f.context->GetPhysicalDeviceProperties().limits);
    {
        const ScopedDescriptorLimit reduced(limits.maxDescriptorSetStorageBuffersDynamic, 1);
        CHECK_FALSE(f.device.RequestPipelineLayout(std::array{layout}));
    }
    const auto* pipelineLayout = f.device.RequestPipelineLayout(std::array{layout});
    REQUIRE(pipelineLayout);
    REQUIRE(ReadShader("triangle_VSMain.vert.spv", f.vertex));
    REQUIRE(ReadShader("triangle_PSMain.frag.spv", f.fragment));
    const auto pipeline = f.RequestPipeline(pipelineLayout);
    REQUIRE(pipeline);
    std::vector<DescriptorSetHandle> pooled;
    for(int i = 0; i < 32; ++i)
    {
        pooled.push_back(f.device.AllocateDescriptorSet(*layout));
        REQUIRE(pooled.back());
    }
    auto&      set       = *pooled.back();
    const auto alignment = f.device.GetMinStorageBufferOffsetAlignment();
    const auto stride    = (48 + alignment - 1) / alignment * alignment;
    REQUIRE(stride <= UINT32_MAX / 2);
    const std::vector<std::byte> bytes(size_t(stride * 2 + 48));
    const auto&                  buffer = f.MakeBuffer(VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bytes);
    CHECK_FALSE(set.WriteStorageBuffer(3, buffer, 0, 48));
    CHECK_FALSE(set.WriteDynamicStorageBuffer(3, buffer, 0, VK_WHOLE_SIZE));
    REQUIRE(set.WriteDynamicStorageBuffer(3, buffer, stride, 48, 1));
    const std::array valid{uint32_t(stride * 2), uint32_t(stride)};
    SECTION("unwritten element")
    {
        auto cmd = f.BeginDraw(*pipeline);
        cmd->BindDescriptorSet(0, set, valid);
        CHECK(cmd->HasError());
    }
    SECTION("count and range")
    {
        REQUIRE(set.WriteDynamicStorageBuffer(3, buffer, 0, 48));
        auto missing = f.BeginDraw(*pipeline);
        missing->BindDescriptorSet(0, set);
        CHECK(missing->HasError());
        auto             overflow = f.BeginDraw(*pipeline);
        const std::array wrongOrder{valid[1], valid[0]};
        overflow->BindDescriptorSet(0, set, wrongOrder);
        CHECK(overflow->HasError());
        if(alignment > 1)
        {
            auto             misaligned = f.BeginDraw(*pipeline);
            const std::array offsets{1u, 0u};
            misaligned->BindDescriptorSet(0, set, offsets);
            CHECK(misaligned->HasError());
        }
        auto cmd = f.BeginDraw(*pipeline);
        cmd->BindDescriptorSet(0, set, valid);
        cmd->BindDescriptorSet(0, set, std::array{0u, 0u});
        REQUIRE_FALSE(cmd->HasError());
        CHECK_FALSE(set.WriteDynamicStorageBuffer(3, buffer, 0, 48));
        cmd->EndRenderPass();
    }
}

TEST_CASE("RHI mipmap image creation, generation and readback", "[rhi][resource]")
{
    CHECK(ComputeMipLevels({0, 0}) == 0);
    CHECK(ComputeMipLevels({1, 1}) == 1);
    CHECK(ComputeMipLevels({4, 2}) == 3);
    CHECK(ComputeMipLevels({4, 4}) == 3);
    CHECK(ComputeMipLevels({16, 8}) == 5);

    DeviceFixture fixture;
    Device&       device = fixture.device;

    CHECK_FALSE(device.CreateImage({
        .format    = VK_FORMAT_R8G8B8A8_UNORM,
        .extent    = {4, 4},
        .usage     = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .mipLevels = 4,
    }));

    const auto image = device.CreateImage({
        .format    = VK_FORMAT_R8G8B8A8_UNORM,
        .extent    = {4, 4},
        .usage     = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        .mipLevels = 0,
    });
    REQUIRE(image);
    CHECK(image->GetMipLevels() == 3);
    CHECK(image->GetView().GetLevelCount() == 3);
    CHECK(image->GetMipExtent(0).width == 4);
    CHECK(image->GetMipExtent(0).height == 4);
    CHECK(image->GetMipExtent(1).width == 2);
    CHECK(image->GetMipExtent(1).height == 2);
    CHECK(image->GetMipExtent(2).width == 1);
    CHECK(image->GetMipExtent(2).height == 1);
    CHECK(image->GetMipExtent(3).width == 0);

    if(!device.SupportsLinearBlit(VK_FORMAT_R8G8B8A8_UNORM))
        return;

    // 4x4 image split into four 2x2 uniform quadrants:
    // top-left: (200, 0, 0, 255), top-right: (0, 200, 0, 255),
    // bottom-left: (0, 0, 200, 255), bottom-right: (200, 200, 200, 255).
    std::array<uint8_t, 4 * 4 * 4> pixels{};
    for(uint32_t y = 0; y < 4; ++y)
    {
        for(uint32_t x = 0; x < 4; ++x)
        {
            const size_t idx = (size_t(y) * 4 + x) * 4;
            if(y < 2 && x < 2)
                pixels[idx] = 200;
            else if(y < 2 && x >= 2)
                pixels[idx + 1] = 200;
            else if(y >= 2 && x < 2)
                pixels[idx + 2] = 200;
            else
                pixels[idx] = pixels[idx + 1] = pixels[idx + 2] = 200;
            pixels[idx + 3] = 255;
        }
    }

    const auto staging  = device.CreateBuffer({.size = pixels.size(), .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT});
    const auto readback = device.CreateBuffer(
        {.size = 4 * 4 + 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT, .memoryType = BufferMemoryType::Readback});
    REQUIRE(staging);
    REQUIRE(readback);
    REQUIRE(staging->WriteHostData(0, std::as_bytes(std::span{pixels})));

    REQUIRE(device.NextFrameContext());
    auto cmd = device.AllocateCommandBuffer();
    REQUIRE(cmd);
    cmd->ImageBarrier(*image, {.srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                               .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                               .dstAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                               .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                               .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}});
    const VkBufferImageCopy uploadRegion{.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {4, 4, 1}};
    cmd->CopyBufferToImage(*staging, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uploadRegion);
    cmd->GenerateMipmaps(*image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);

    const VkBufferImageCopy readMip1{
        .bufferOffset = 0, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 1, 0, 1}, .imageExtent = {2, 2, 1}};
    const VkBufferImageCopy readMip2{
        .bufferOffset = 16, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 2, 0, 1}, .imageExtent = {1, 1, 1}};
    cmd->CopyImageToBuffer(*image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, *readback, readMip1);
    cmd->CopyImageToBuffer(*image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, *readback, readMip2);
    REQUIRE_FALSE(cmd->HasError());

    FenceHandle done;
    REQUIRE(device.Submit(cmd, &done));
    REQUIRE(done);
    REQUIRE(done->WaitFence());

    std::array<uint8_t, 20> out{};
    REQUIRE(readback->ReadHostData(0, std::as_writable_bytes(std::span{out})));
    // Mip 1 (2x2): each texel equals its uniform 2x2 quadrant.
    CHECK(out[0] == 200);
    CHECK(out[1] == 0);
    CHECK(out[5] == 200);
    CHECK(out[10] == 200);
    CHECK(out[12] == 200);
    CHECK(out[13] == 200);
    CHECK(out[14] == 200);
    // Mip 2 (1x1): average of the 4 quadrants -> (100, 100, 100, 255).
    CHECK(std::abs(int(out[16]) - 100) <= 1);
    CHECK(std::abs(int(out[17]) - 100) <= 1);
    CHECK(std::abs(int(out[18]) - 100) <= 1);
    CHECK(out[19] == 255);
}
