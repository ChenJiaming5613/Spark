#include "device.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <new>
#include <string>
#include <utility>
#include "descriptor_set_allocator.h"
#include "graphics_pipeline.h"
#include "base/log.h"
#include "profiler/profiler.h"
#include "vma.h"

namespace spark::rhi {

namespace {

struct DescriptorCounts
{
    uint64_t uniformBuffers        = 0;
    uint64_t dynamicStorageBuffers = 0;
    uint64_t storageBuffers        = 0;
    uint64_t combinedImageSamplers = 0;
    uint64_t sampledImages         = 0;
    uint64_t samplers              = 0;

    void Add(const VkDescriptorSetLayoutBinding& binding)
    {
        if(binding.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
            uniformBuffers += binding.descriptorCount;
        else if(binding.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER)
            storageBuffers += binding.descriptorCount;
        else if(binding.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)
            dynamicStorageBuffers += binding.descriptorCount;
        else if(binding.descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)
            combinedImageSamplers += binding.descriptorCount;
        else if(binding.descriptorType == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE)
            sampledImages += binding.descriptorCount;
        else if(binding.descriptorType == VK_DESCRIPTOR_TYPE_SAMPLER)
            samplers += binding.descriptorCount;
    }

    uint64_t SampledImageCount() const { return sampledImages + combinedImageSamplers; }
    uint64_t SamplerCount() const { return samplers + combinedImageSamplers; }
    uint64_t Total() const { return uniformBuffers + storageBuffers + dynamicStorageBuffers + SampledImageCount(); }
};

struct PipelineDescriptorCounts
{
    DescriptorCounts all;
    DescriptorCounts vertex;
    DescriptorCounts fragment;
};

PipelineDescriptorCounts CountPipelineDescriptors(std::span<const DescriptorSetLayout* const> layouts)
{
    PipelineDescriptorCounts counts;
    for(const auto* layout : layouts)
    {
        for(const auto& binding : layout->GetBindings())
        {
            counts.all.Add(binding);
            if(binding.stageFlags & VK_SHADER_STAGE_VERTEX_BIT)
                counts.vertex.Add(binding);
            if(binding.stageFlags & VK_SHADER_STAGE_FRAGMENT_BIT)
                counts.fragment.Add(binding);
        }
    }
    return counts;
}

bool CheckDescriptorLimit(uint64_t count, uint32_t limit, const char* name, const char* scope)
{
    if(count <= limit)
        return true;

    SPARK_LOG_ERROR("{} descriptor resources ({}) exceed {} ({}).", scope, count, name, limit);
    return false;
}

bool CheckStageDescriptorLimits(const DescriptorCounts& counts, const VkPhysicalDeviceLimits& limits, const char* stage)
{
    return CheckDescriptorLimit(counts.uniformBuffers, limits.maxPerStageDescriptorUniformBuffers,
                                "maxPerStageDescriptorUniformBuffers", stage)
           && CheckDescriptorLimit(counts.storageBuffers + counts.dynamicStorageBuffers,
                                   limits.maxPerStageDescriptorStorageBuffers, "maxPerStageDescriptorStorageBuffers", stage)
           && CheckDescriptorLimit(counts.SamplerCount(), limits.maxPerStageDescriptorSamplers, "maxPerStageDescriptorSamplers", stage)
           && CheckDescriptorLimit(counts.SampledImageCount(), limits.maxPerStageDescriptorSampledImages,
                                   "maxPerStageDescriptorSampledImages", stage);
}

}  // namespace

Device::Device()
    : m_framebufferAllocator(*this)
{
}

Device::~Device()
{
    if(m_device != VK_NULL_HANDLE)
    {
        WaitIdle();
    }

    ShutdownGpuProfiler();
    UnregisterSwapchainImages();
    m_graphicsPipelines.clear();
    m_pipelineLayouts.clear();
    m_samplers.clear();
    m_descriptorSetAllocators.clear();
    m_descriptorSetLayouts.clear();
    if(m_allocator != nullptr)
    {
        vmaDestroyAllocator(m_allocator);
        m_allocator = nullptr;
    }
}

bool Device::SetContext(const Context& context)
{
    m_context        = &context;
    m_instance       = context.GetInstance();
    m_physicalDevice = context.GetPhysicalDevice();
    m_device         = context.GetDevice();
    m_queueInfo      = context.GetQueueInfo();

    if(m_allocator != nullptr)
    {
        vmaDestroyAllocator(m_allocator);
        m_allocator = nullptr;
    }

    VmaAllocatorCreateInfo allocatorInfo{};
    allocatorInfo.physicalDevice   = m_physicalDevice;
    allocatorInfo.device           = m_device;
    allocatorInfo.instance         = m_instance;
    allocatorInfo.vulkanApiVersion = VK_API_VERSION_1_1;

    VmaVulkanFunctions vulkanFunctions{};
    const VkResult     importResult = vmaImportVulkanFunctionsFromVolk(&allocatorInfo, &vulkanFunctions);
    if(importResult != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaImportVulkanFunctionsFromVolk failed ({})", static_cast<int>(importResult));
        return false;
    }
    allocatorInfo.pVulkanFunctions = &vulkanFunctions;

    const VkResult result = vmaCreateAllocator(&allocatorInfo, &m_allocator);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaCreateAllocator failed ({})", static_cast<int>(result));
        m_allocator = nullptr;
        return false;
    }

    if(!InitFrameContexts(2))
    {
        SPARK_LOG_ERROR("Failed to initialize frame contexts.");
        return false;
    }

    SelectDefaultDepthImageFormat();
    InitGpuProfiler();
    return true;
}

void Device::SelectDefaultDepthImageFormat()
{
    m_defaultDepthImageFormat = VK_FORMAT_UNDEFINED;
    if(m_physicalDevice == VK_NULL_HANDLE)
        return;

    constexpr VkFormat Candidates[] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM};
    for(VkFormat format : Candidates)
    {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(m_physicalDevice, format, &properties);
        if((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0)
        {
            m_defaultDepthImageFormat = format;
            if(format == VK_FORMAT_D32_SFLOAT)
                SPARK_LOG_INFO("[RHI] Default depth format: VK_FORMAT_D32_SFLOAT");
            else if(format == VK_FORMAT_D16_UNORM)
                SPARK_LOG_INFO("[RHI] Default depth format: VK_FORMAT_D16_UNORM");
            return;
        }
    }
    SPARK_LOG_WARN("[RHI] No supported default depth format; ColorDepth render passes are unavailable.");
}

const ImageView* Device::GetOrCreateDefaultDepthAttachment(VkExtent2D extent)
{
    if(m_device == VK_NULL_HANDLE || m_allocator == nullptr || extent.width == 0 || extent.height == 0
       || m_defaultDepthImageFormat == VK_FORMAT_UNDEFINED)
    {
        SPARK_LOG_ERROR("Default depth attachment is unavailable.");
        return nullptr;
    }

    if(m_defaultDepthImage)
    {
        if(m_defaultDepthImageGeneration == m_swapchainImageGeneration
           && m_defaultDepthImageExtent.width == extent.width && m_defaultDepthImageExtent.height == extent.height
           && m_defaultDepthImage->GetFormat() == m_defaultDepthImageFormat && m_defaultDepthImage->IsValid())
        {
            return &m_defaultDepthImage->GetView();
        }
        SPARK_LOG_ERROR("Default depth attachment does not match the current swapchain generation or extent.");
        return nullptr;
    }

    ImageHandle depthImage = CreateImage(
        {.format = m_defaultDepthImageFormat, .extent = extent, .usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT});
    if(!depthImage || !depthImage->IsValid())
    {
        SPARK_LOG_ERROR("Failed to create the default depth attachment.");
        return nullptr;
    }

    m_defaultDepthImage           = std::move(depthImage);
    m_defaultDepthImageGeneration = m_swapchainImageGeneration;
    m_defaultDepthImageExtent     = extent;
    return &m_defaultDepthImage->GetView();
}

BufferHandle Device::CreateBuffer(const BufferCreateInfo& bufferCreateInfo)
{
    if(m_device == VK_NULL_HANDLE || m_allocator == nullptr || bufferCreateInfo.size == 0 || bufferCreateInfo.usage == 0
       || (bufferCreateInfo.memoryType != BufferMemoryType::HostVisible && bufferCreateInfo.memoryType != BufferMemoryType::DeviceLocal
           && bufferCreateInfo.memoryType != BufferMemoryType::Readback))
    {
        SPARK_LOG_ERROR("Invalid buffer request.");
        return {};
    }

    const VkBufferCreateInfo vkBufferCreateInfo{
        .sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size        = bufferCreateInfo.size,
        .usage       = bufferCreateInfo.usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    VmaAllocationCreateInfo allocationInfo{};
    if(bufferCreateInfo.memoryType == BufferMemoryType::HostVisible)
    {
        allocationInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocationInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
    }
    else if(bufferCreateInfo.memoryType == BufferMemoryType::Readback)
    {
        allocationInfo.usage          = VMA_MEMORY_USAGE_AUTO;
        allocationInfo.flags          = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
        allocationInfo.preferredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    }
    else
    {
        allocationInfo.usage         = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        allocationInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    }

    VkBuffer      buffer     = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    if(vmaCreateBuffer(m_allocator, &vkBufferCreateInfo, &allocationInfo, &buffer, &allocation, nullptr) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaCreateBuffer failed.");
        return {};
    }

    return BufferHandle(new Buffer(*this, m_allocator, buffer, allocation, bufferCreateInfo));
}

bool Device::SupportsLinearBlit(VkFormat format) const
{
    if(m_physicalDevice == VK_NULL_HANDLE || format == VK_FORMAT_UNDEFINED)
        return false;

    VkFormatProperties formatProperties{};
    vkGetPhysicalDeviceFormatProperties(m_physicalDevice, format, &formatProperties);
    constexpr VkFormatFeatureFlags required = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT
                                              | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    return (formatProperties.optimalTilingFeatures & required) == required;
}

bool Device::SupportsSampledImageFormat(VkFormat format) const
{
    if(m_physicalDevice == VK_NULL_HANDLE || !m_context || format == VK_FORMAT_UNDEFINED)
        return false;

    const bool isBCFormat = format >= VK_FORMAT_BC1_RGB_UNORM_BLOCK && format <= VK_FORMAT_BC7_SRGB_BLOCK;
    if(isBCFormat && m_context->GetDeviceFeatures().features.textureCompressionBC != VK_TRUE)
        return false;

    VkFormatProperties formatProperties{};
    vkGetPhysicalDeviceFormatProperties(m_physicalDevice, format, &formatProperties);
    constexpr VkFormatFeatureFlags required = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    return (formatProperties.optimalTilingFeatures & required) == required;
}

ImageHandle Device::CreateImage(const ImageCreateInfo& imageCreateInfo)
{
    if(m_device == VK_NULL_HANDLE || m_allocator == nullptr || imageCreateInfo.format == VK_FORMAT_UNDEFINED
       || imageCreateInfo.extent.width == 0 || imageCreateInfo.extent.height == 0 || imageCreateInfo.usage == 0)
    {
        SPARK_LOG_ERROR("Invalid image request.");
        return {};
    }

    const uint32_t maxMipLevelsForExtent = ComputeMipLevels(imageCreateInfo.extent);
    const uint32_t mipLevels = imageCreateInfo.mipLevels == 0 ? maxMipLevelsForExtent : imageCreateInfo.mipLevels;
    if(mipLevels == 0 || mipLevels > maxMipLevelsForExtent)
    {
        SPARK_LOG_ERROR("Invalid image mipLevels ({}) for extent {}x{} (max {}).", imageCreateInfo.mipLevels,
                        imageCreateInfo.extent.width, imageCreateInfo.extent.height, maxMipLevelsForExtent);
        return {};
    }

    const bool usesDepthStencil = (imageCreateInfo.usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0;
    if(usesDepthStencil && !IsDepthStencilFormat(imageCreateInfo.format))
    {
        SPARK_LOG_ERROR("Depth/stencil attachment usage requires a depth/stencil format.");
        return {};
    }

    VkFormatProperties formatProperties{};
    vkGetPhysicalDeviceFormatProperties(m_physicalDevice, imageCreateInfo.format, &formatProperties);
    VkFormatFeatureFlags requiredFeatures = 0;
    if((imageCreateInfo.usage & VK_IMAGE_USAGE_SAMPLED_BIT) != 0)
        requiredFeatures |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if((imageCreateInfo.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0)
        requiredFeatures |= VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
    if((imageCreateInfo.usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0)
        requiredFeatures |= VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
    if((imageCreateInfo.usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0)
        requiredFeatures |= VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    if(usesDepthStencil)
        requiredFeatures |= VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if((formatProperties.optimalTilingFeatures & requiredFeatures) != requiredFeatures)
    {
        SPARK_LOG_ERROR("Image format does not support the requested optimal tiling features.");
        return {};
    }

    VkImageFormatProperties imageProperties{};
    VkResult result = vkGetPhysicalDeviceImageFormatProperties(m_physicalDevice, imageCreateInfo.format, VK_IMAGE_TYPE_2D,
                                                               VK_IMAGE_TILING_OPTIMAL, imageCreateInfo.usage, 0, &imageProperties);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkGetPhysicalDeviceImageFormatProperties failed ({})", static_cast<int>(result));
        return {};
    }
    if(imageCreateInfo.extent.width > imageProperties.maxExtent.width
       || imageCreateInfo.extent.height > imageProperties.maxExtent.height || imageProperties.maxExtent.depth == 0
       || mipLevels > imageProperties.maxMipLevels || imageProperties.maxArrayLayers == 0
       || (imageProperties.sampleCounts & VK_SAMPLE_COUNT_1_BIT) == 0)
    {
        SPARK_LOG_ERROR("Image dimensions or mipLevels exceed device limits.");
        return {};
    }

    const VkImageCreateInfo vkImageCreateInfo{
        .sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .imageType     = VK_IMAGE_TYPE_2D,
        .format        = imageCreateInfo.format,
        .extent        = {imageCreateInfo.extent.width, imageCreateInfo.extent.height, 1},
        .mipLevels     = mipLevels,
        .arrayLayers   = 1,
        .samples       = VK_SAMPLE_COUNT_1_BIT,
        .tiling        = VK_IMAGE_TILING_OPTIMAL,
        .usage         = imageCreateInfo.usage,
        .sharingMode   = VK_SHARING_MODE_EXCLUSIVE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    };
    VmaAllocationCreateInfo allocationInfo{};
    allocationInfo.usage         = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    allocationInfo.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    VkImage       image      = VK_NULL_HANDLE;
    VmaAllocation allocation = nullptr;
    result = vmaCreateImage(m_allocator, &vkImageCreateInfo, &allocationInfo, &image, &allocation, nullptr);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vmaCreateImage failed ({})", static_cast<int>(result));
        return {};
    }

    ImageCreateInfo resolvedInfo = imageCreateInfo;
    resolvedInfo.mipLevels       = mipLevels;
    ImageHandle handle(new Image(*this, m_allocator, image, allocation, resolvedInfo));
    if(!handle->IsValid())
        return {};
    return handle;
}

const Sampler* Device::RequestSampler(const SamplerCreateInfo& samplerCreateInfo)
{
    const auto isValidFilter = [](VkFilter filter) { return filter == VK_FILTER_NEAREST || filter == VK_FILTER_LINEAR; };
    const auto isValidMipmapMode = [](VkSamplerMipmapMode mode) {
        return mode == VK_SAMPLER_MIPMAP_MODE_NEAREST || mode == VK_SAMPLER_MIPMAP_MODE_LINEAR;
    };
    const auto isValidAddressMode = [](VkSamplerAddressMode mode) {
        return mode == VK_SAMPLER_ADDRESS_MODE_REPEAT || mode == VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT
               || mode == VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    };

    if(m_device == VK_NULL_HANDLE || !isValidFilter(samplerCreateInfo.minFilter)
       || !isValidFilter(samplerCreateInfo.magFilter) || !isValidMipmapMode(samplerCreateInfo.mipmapMode)
       || !isValidAddressMode(samplerCreateInfo.addressModeU) || !isValidAddressMode(samplerCreateInfo.addressModeV)
       || !isValidAddressMode(samplerCreateInfo.addressModeW) || !std::isfinite(samplerCreateInfo.mipLodBias)
       || !std::isfinite(samplerCreateInfo.minLod) || !std::isfinite(samplerCreateInfo.maxLod)
       || samplerCreateInfo.minLod < 0.0F || samplerCreateInfo.minLod > samplerCreateInfo.maxLod)
    {
        SPARK_LOG_ERROR("Invalid sampler request.");
        return nullptr;
    }

    for(const std::unique_ptr<Sampler>& existing : m_samplers)
    {
        if(existing->Matches(samplerCreateInfo))
            return existing.get();
    }

    const VkSamplerCreateInfo vkSamplerCreateInfo{
        .sType                   = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter               = samplerCreateInfo.magFilter,
        .minFilter               = samplerCreateInfo.minFilter,
        .mipmapMode              = samplerCreateInfo.mipmapMode,
        .addressModeU            = samplerCreateInfo.addressModeU,
        .addressModeV            = samplerCreateInfo.addressModeV,
        .addressModeW            = samplerCreateInfo.addressModeW,
        .mipLodBias              = samplerCreateInfo.mipLodBias,
        .anisotropyEnable        = VK_FALSE,
        .maxAnisotropy           = 1.0F,
        .compareEnable           = VK_FALSE,
        .compareOp               = VK_COMPARE_OP_ALWAYS,
        .minLod                  = samplerCreateInfo.minLod,
        .maxLod                  = samplerCreateInfo.maxLod,
        .borderColor             = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
        .unnormalizedCoordinates = VK_FALSE,
    };

    VkSampler      sampler = VK_NULL_HANDLE;
    const VkResult result  = vkCreateSampler(m_device, &vkSamplerCreateInfo, nullptr, &sampler);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateSampler failed ({})", static_cast<int>(result));
        return nullptr;
    }

    auto        entry   = std::unique_ptr<Sampler>(new Sampler(*this, sampler, samplerCreateInfo));
    const auto* created = entry.get();
    m_samplers.push_back(std::move(entry));
    return created;
}

const DescriptorSetLayout* Device::RequestDescriptorSetLayout(std::span<const VkDescriptorSetLayoutBinding> bindings)
{
    if(m_device == VK_NULL_HANDLE || bindings.empty() || bindings.size() > 64)
    {
        SPARK_LOG_ERROR("Invalid descriptor set layout request.");
        return nullptr;
    }

    std::vector<bool> usedBindings(64, false);
    for(const VkDescriptorSetLayoutBinding& binding : bindings)
    {
        if(binding.binding >= usedBindings.size() || usedBindings[binding.binding]
           || binding.pImmutableSamplers != nullptr || binding.descriptorCount == 0)
        {
            SPARK_LOG_ERROR("Invalid descriptor set layout binding.");
            return nullptr;
        }

        constexpr VkShaderStageFlags supportedStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        if(binding.descriptorType == VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)
        {
            if((binding.stageFlags & VK_SHADER_STAGE_FRAGMENT_BIT) == 0)
            {
                SPARK_LOG_ERROR("Invalid descriptor set layout binding stages.");
                return nullptr;
            }
        }
        else if(binding.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER || binding.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                || binding.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC
                || binding.descriptorType == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE || binding.descriptorType == VK_DESCRIPTOR_TYPE_SAMPLER)
        {
            if(binding.stageFlags == 0 || (binding.stageFlags & ~supportedStages) != 0)
            {
                SPARK_LOG_ERROR("Invalid descriptor set layout binding stages.");
                return nullptr;
            }
        }
        else
        {
            SPARK_LOG_ERROR("Invalid descriptor set layout binding type.");
            return nullptr;
        }
        usedBindings[binding.binding] = true;
    }

    for(const std::unique_ptr<DescriptorSetLayout>& existing : m_descriptorSetLayouts)
    {
        if(existing->Matches(bindings))
            return existing.get();
    }

    if(!DescriptorSetAllocator::ComputePoolBudget(bindings))
    {
        SPARK_LOG_ERROR("Descriptor set layout exceeds the descriptor pool budget.");
        return nullptr;
    }

    std::vector<VkDescriptorSetLayoutBinding> normalized(bindings.begin(), bindings.end());
    for(VkDescriptorSetLayoutBinding& binding : normalized)
        binding.pImmutableSamplers = nullptr;

    const VkDescriptorSetLayoutCreateInfo createInfo{
        .sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = static_cast<uint32_t>(normalized.size()),
        .pBindings    = normalized.data(),
    };
    VkDescriptorSetLayoutSupport support{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_SUPPORT};
    vkGetDescriptorSetLayoutSupport(m_device, &createInfo, &support);
    if(!support.supported)
    {
        SPARK_LOG_ERROR("Descriptor set layout is unsupported by the Vulkan device.");
        return nullptr;
    }

    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    const VkResult        result = vkCreateDescriptorSetLayout(m_device, &createInfo, nullptr, &layout);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateDescriptorSetLayout failed ({})", static_cast<int>(result));
        return nullptr;
    }

    auto entry = std::unique_ptr<DescriptorSetLayout>(new DescriptorSetLayout(*this, layout, std::move(normalized)));
    const auto* created = entry.get();
    m_descriptorSetLayouts.push_back(std::move(entry));
    return created;
}

const DescriptorSetLayout* Device::RequestEmptyDescriptorSetLayout()
{
    if(m_device == VK_NULL_HANDLE)
        return nullptr;

    for(const std::unique_ptr<DescriptorSetLayout>& existing : m_descriptorSetLayouts)
    {
        if(existing->Matches({}))
            return existing.get();
    }

    const VkDescriptorSetLayoutCreateInfo createInfo{
        .sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = 0,
        .pBindings    = nullptr,
    };
    VkDescriptorSetLayout layout = VK_NULL_HANDLE;
    const VkResult        result = vkCreateDescriptorSetLayout(m_device, &createInfo, nullptr, &layout);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateDescriptorSetLayout (empty placeholder) failed ({})", static_cast<int>(result));
        return nullptr;
    }

    auto        entry   = std::unique_ptr<DescriptorSetLayout>(new DescriptorSetLayout(*this, layout, {}));
    const auto* created = entry.get();
    m_descriptorSetLayouts.push_back(std::move(entry));
    return created;
}

VkDeviceSize Device::GetMinStorageBufferOffsetAlignment() const
{
    return m_context ? m_context->GetPhysicalDeviceProperties().limits.minStorageBufferOffsetAlignment : 1;
}

bool Device::ValidateBufferDescriptorRange(VkDescriptorType type, VkDeviceSize bufferSize, VkDeviceSize offset, VkDeviceSize& inOutRange) const
{
    if(m_context == nullptr)
    {
        SPARK_LOG_ERROR("Buffer descriptor range validation requires a bound Context.");
        return false;
    }
    if(offset >= bufferSize)
    {
        SPARK_LOG_ERROR("Buffer offset {} is outside buffer size {}.", offset, bufferSize);
        return false;
    }

    const VkPhysicalDeviceLimits& limits  = m_context->GetPhysicalDeviceProperties().limits;
    const bool                    uniform = type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    const VkDeviceSize alignment = uniform ? limits.minUniformBufferOffsetAlignment : limits.minStorageBufferOffsetAlignment;
    const VkDeviceSize maxRange = uniform ? limits.maxUniformBufferRange : limits.maxStorageBufferRange;
    if(alignment > 1 && offset % alignment != 0)
    {
        SPARK_LOG_ERROR("Buffer offset {} violates alignment {}.", offset, alignment);
        return false;
    }

    const VkDeviceSize available = bufferSize - offset;
    if(inOutRange == VK_WHOLE_SIZE)
    {
        inOutRange = available;
    }
    else if(inOutRange == 0 || inOutRange > available)
    {
        SPARK_LOG_ERROR("Buffer range {} is invalid for buffer size {} at offset {}.", inOutRange, bufferSize, offset);
        return false;
    }

    if(inOutRange > maxRange)
    {
        SPARK_LOG_ERROR("Buffer range {} exceeds device limit {}.", inOutRange, maxRange);
        return false;
    }
    return true;
}

const PipelineLayout* Device::RequestPipelineLayout(std::span<const DescriptorSetLayout* const> setLayouts,
                                                    std::span<const VkPushConstantRange>        pushConstantRanges)
{
    if(m_device == VK_NULL_HANDLE || m_context == nullptr)
    {
        SPARK_LOG_ERROR("Invalid pipeline layout request.");
        return nullptr;
    }
    const auto& limits = m_context->GetPhysicalDeviceProperties().limits;
    if(setLayouts.size() > MaxDescriptorSetCount || setLayouts.size() > limits.maxBoundDescriptorSets)
    {
        SPARK_LOG_ERROR("Requested {} descriptor sets, engine limit {}, device limit {}.", setLayouts.size(),
                        MaxDescriptorSetCount, limits.maxBoundDescriptorSets);
        return nullptr;
    }
    for(const DescriptorSetLayout* layout : setLayouts)
    {
        if(layout == nullptr || layout->GetDevice() != this || !layout->IsValid())
        {
            SPARK_LOG_ERROR("Pipeline layout references an invalid descriptor set layout.");
            return nullptr;
        }
    }

    const auto counts = CountPipelineDescriptors(setLayouts);
    // Only combined bindings may include other stages, and all of them also include fragment.
    if(!CheckDescriptorLimit(counts.all.uniformBuffers, limits.maxDescriptorSetUniformBuffers, "maxDescriptorSetUniformBuffers", "Pipeline layout")
       || !CheckDescriptorLimit(counts.all.storageBuffers, limits.maxDescriptorSetStorageBuffers,
                                "maxDescriptorSetStorageBuffers", "Pipeline layout")
       || !CheckDescriptorLimit(counts.all.dynamicStorageBuffers, limits.maxDescriptorSetStorageBuffersDynamic,
                                "maxDescriptorSetStorageBuffersDynamic", "Pipeline layout")
       || !CheckDescriptorLimit(counts.all.SamplerCount(), limits.maxDescriptorSetSamplers, "maxDescriptorSetSamplers", "Pipeline layout")
       || !CheckDescriptorLimit(counts.all.SampledImageCount(), limits.maxDescriptorSetSampledImages,
                                "maxDescriptorSetSampledImages", "Pipeline layout")
       || !CheckStageDescriptorLimits(counts.vertex, limits, "Vertex stage")
       || !CheckStageDescriptorLimits(counts.fragment, limits, "Fragment stage"))
        return nullptr;

    constexpr VkShaderStageFlags supportedStages      = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    const uint32_t               maxPushConstantsSize = limits.maxPushConstantsSize;
    VkShaderStageFlags           usedStages           = 0;
    for(const VkPushConstantRange& range : pushConstantRanges)
    {
        if(range.stageFlags == 0 || (range.stageFlags & ~supportedStages) != 0 || range.size == 0
           || (range.offset % 4U) != 0 || (range.size % 4U) != 0 || range.offset > maxPushConstantsSize
           || range.size > maxPushConstantsSize - range.offset || (range.stageFlags & usedStages) != 0)
        {
            SPARK_LOG_ERROR("Invalid push constant range (stage={}, offset={}, size={}, max={}).", range.stageFlags,
                            range.offset, range.size, maxPushConstantsSize);
            return nullptr;
        }
        usedStages |= range.stageFlags;
    }

    std::vector<VkPushConstantRange> normalizedRanges(pushConstantRanges.begin(), pushConstantRanges.end());
    std::sort(normalizedRanges.begin(), normalizedRanges.end(), [](const VkPushConstantRange& a, const VkPushConstantRange& b) {
        if(a.offset != b.offset)
            return a.offset < b.offset;
        if(a.size != b.size)
            return a.size < b.size;
        return a.stageFlags < b.stageFlags;
    });

    for(const std::unique_ptr<PipelineLayout>& existing : m_pipelineLayouts)
    {
        if(existing->Matches(setLayouts, normalizedRanges))
            return existing.get();
    }

    std::vector<VkDescriptorSetLayout> nativeLayouts;
    nativeLayouts.reserve(setLayouts.size());
    for(const DescriptorSetLayout* layout : setLayouts)
        nativeLayouts.push_back(layout->GetLayout());

    const VkPipelineLayoutCreateInfo createInfo{
        .sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount         = static_cast<uint32_t>(nativeLayouts.size()),
        .pSetLayouts            = nativeLayouts.empty() ? nullptr : nativeLayouts.data(),
        .pushConstantRangeCount = static_cast<uint32_t>(normalizedRanges.size()),
        .pPushConstantRanges    = normalizedRanges.empty() ? nullptr : normalizedRanges.data(),
    };
    VkPipelineLayout layout = VK_NULL_HANDLE;
    const VkResult   result = vkCreatePipelineLayout(m_device, &createInfo, nullptr, &layout);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreatePipelineLayout failed ({})", static_cast<int>(result));
        return nullptr;
    }

    std::vector<const DescriptorSetLayout*> owners(setLayouts.begin(), setLayouts.end());
    auto                                    entry =
        std::unique_ptr<PipelineLayout>(new PipelineLayout(*this, layout, std::move(owners), std::move(normalizedRanges)));
    const auto* created = entry.get();
    m_pipelineLayouts.push_back(std::move(entry));
    return created;
}

const PipelineLayout* Device::RequestPipelineLayoutFromShaders(std::span<const ShaderStageInfo> stages,
                                                               std::span<const DescriptorBindingOverride> bindingOverrides)
{
    ShaderReflection reflection;
    if(!ReflectProgram(stages, reflection))
        return nullptr;
    return RequestPipelineLayoutFromReflection(reflection, bindingOverrides);
}

const PipelineLayout* Device::RequestPipelineLayoutFromReflection(const ShaderReflection& reflection,
                                                                  std::span<const DescriptorBindingOverride> bindingOverrides)
{
    if(m_device == VK_NULL_HANDLE || m_context == nullptr)
    {
        SPARK_LOG_ERROR("Invalid reflected pipeline layout request.");
        return nullptr;
    }
    if(reflection.setBindings.size() > MaxDescriptorSetCount)
    {
        SPARK_LOG_ERROR("Reflected descriptor set count {} exceeds MaxDescriptorSetCount ({}).",
                        reflection.setBindings.size(), MaxDescriptorSetCount);
        return nullptr;
    }

    auto setBindings = reflection.setBindings;
    for(size_t i = 0; i < bindingOverrides.size(); ++i)
    {
        const DescriptorBindingOverride& ov = bindingOverrides[i];
        for(size_t j = 0; j < i; ++j)
        {
            if(bindingOverrides[j].set == ov.set && bindingOverrides[j].binding == ov.binding)
            {
                SPARK_LOG_ERROR("Duplicate descriptor binding override for ({}, {}).", ov.set, ov.binding);
                return nullptr;
            }
        }
        if(ov.set >= setBindings.size())
        {
            SPARK_LOG_ERROR("Descriptor binding override ({}, {}) references a missing descriptor set.", ov.set, ov.binding);
            return nullptr;
        }
        auto&      bindings = setBindings[ov.set];
        const auto it = std::find_if(bindings.begin(), bindings.end(),
                                     [&](const VkDescriptorSetLayoutBinding& b) { return b.binding == ov.binding; });
        if(it == bindings.end())
        {
            SPARK_LOG_ERROR("Descriptor binding override ({}, {}) references a missing binding.", ov.set, ov.binding);
            return nullptr;
        }
        const bool validOverride =
            (it->descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER && ov.descriptorType == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)
            || (it->descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER && ov.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC);
        if(!validOverride)
        {
            SPARK_LOG_ERROR("Invalid descriptor type override at ({}, {}): {} -> {}.", ov.set, ov.binding,
                            static_cast<int>(it->descriptorType), static_cast<int>(ov.descriptorType));
            return nullptr;
        }
        it->descriptorType = ov.descriptorType;
    }

    std::vector<const DescriptorSetLayout*> setLayouts;
    setLayouts.reserve(setBindings.size());
    for(const auto& bindings : setBindings)
    {
        const DescriptorSetLayout* setLayout =
            bindings.empty() ? RequestEmptyDescriptorSetLayout() : RequestDescriptorSetLayout(bindings);
        if(setLayout == nullptr)
            return nullptr;
        setLayouts.push_back(setLayout);
    }

    return RequestPipelineLayout(setLayouts, reflection.pushConstantRanges);
}

DescriptorSetHandle Device::AllocateDescriptorSet(const DescriptorSetLayout& layout)
{
    if(m_device == VK_NULL_HANDLE || layout.GetDevice() != this || !layout.IsValid() || layout.GetBindings().empty())
    {
        SPARK_LOG_ERROR("Invalid descriptor set allocation request.");
        return {};
    }

    try
    {
        auto allocator = m_descriptorSetAllocators.find(&layout);
        if(allocator == m_descriptorSetAllocators.end())
        {
            if(std::none_of(m_descriptorSetLayouts.begin(), m_descriptorSetLayouts.end(),
                            [&layout](const auto& entry) { return entry.get() == &layout; }))
            {
                SPARK_LOG_ERROR("Descriptor set allocation requires a cached layout from this Device.");
                return {};
            }

            const auto budget = DescriptorSetAllocator::ComputePoolBudget(layout.GetBindings());
            if(!budget)
            {
                SPARK_LOG_ERROR("Descriptor set layout exceeds the descriptor pool budget.");
                return {};
            }
            allocator = m_descriptorSetAllocators
                            .emplace(&layout, std::make_unique<DescriptorSetAllocator>(*this, layout, *budget))
                            .first;
        }
        return allocator->second->Allocate();
    }
    catch(const std::bad_alloc&)
    {
        SPARK_LOG_ERROR("Host allocation failed for descriptor set layout {}.", static_cast<const void*>(&layout));
        return {};
    }
}

bool Device::InitFrameContexts(uint32_t frameContextCount)
{
    m_frameContexts.clear();
    m_frameContexts.reserve(frameContextCount);
    for(uint32_t frameContextIndex = 0; frameContextIndex < frameContextCount; ++frameContextIndex)
    {
        auto frame = std::make_unique<FrameContext>(this, frameContextIndex);
        if(!frame->IsValid())
        {
            SPARK_LOG_ERROR("Frame context {} was not fully initialized.", frameContextIndex);
            m_frameContexts.clear();
            return false;
        }
        m_frameContexts.push_back(std::move(frame));
    }
    return true;
}

bool Device::NextFrameContext()
{
    m_frameContextIndex++;
    if(m_frameContextIndex >= m_frameContexts.size())
    {
        m_frameContextIndex = 0;
    }

    FrameContext& frame = GetFrameContext();
    frame.ready         = frame.Begin();
    if(!frame.ready)
        return false;

    ++m_frameId;
    return true;
}

SemaphoreHandle Device::CreateSemaphore(const SemaphoreCreateInfo& semaphoreCreateInfo)
{
    if(semaphoreCreateInfo.semaphoreType != VK_SEMAPHORE_TYPE_BINARY_KHR)
        return nullptr;

    const VkSemaphoreCreateInfo vkSemaphoreCreateInfo{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore                 semaphore = VK_NULL_HANDLE;
    const VkResult              result    = vkCreateSemaphore(m_device, &vkSemaphoreCreateInfo, nullptr, &semaphore);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateSemaphore failed ({})", static_cast<int>(result));
        return {};
    }
    return SemaphoreHandle(new Semaphore(*this, semaphore, semaphoreCreateInfo));
}

VkQueue Device::GetPresentQueue() const
{
    const uint32_t graphicsIndex = static_cast<uint32_t>(QueueType::Graphics);
    if((m_queueInfo.presentableQueueMask & (1U << graphicsIndex)) == 0)
        return VK_NULL_HANDLE;
    return m_queueInfo.queues[graphicsIndex];
}

SemaphoreHandle Device::GetRenderAcquireSemaphore()
{
    return GetFrameContext().renderAcquireSemaphore;
}

bool Device::RegisterSwapchainImages(std::span<const VkImage> images, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageLayout swapchainLayout)
{
    SPARK_ASSERT(m_swapchainImages.empty());
    if(images.empty() || extent.width == 0 || extent.height == 0 || format == VK_FORMAT_UNDEFINED
       || (usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0 || swapchainLayout == VK_IMAGE_LAYOUT_UNDEFINED)
        return false;

    const ImageCreateInfo imageCreateInfo{
        .format = format,
        .extent = extent,
        .usage  = usage,
    };

    std::vector<ImageHandle> swapchainImages;
    swapchainImages.reserve(images.size());
    for(auto image : images)
    {
        ImageHandle backBuffer(new Image(*this, image, imageCreateInfo));
        backBuffer->SetSwapchainLayout(swapchainLayout);
        if(!backBuffer->IsValid())
        {
            SPARK_LOG_ERROR("Failed to create swapchain image wrapper.");
            return false;
        }
        swapchainImages.push_back(std::move(backBuffer));
    }
    m_swapchainImages = std::move(swapchainImages);
    return true;
}

void Device::UnregisterSwapchainImages()
{
    for(auto& frame : m_frameContexts)
    {
        frame->swapchainImageIndex = UINT32_MAX;
        frame->swapchainImageView  = nullptr;
        frame->swapchainFrameState = SwapchainFrameState::Idle;
        frame->renderFinishedSemaphore.Reset();
        frame->backbufferView = nullptr;
        frame->frameStarted   = false;
    }
    m_framebufferAllocator.Clear();
    m_defaultDepthImage.Reset();
    m_defaultDepthImageGeneration = 0;
    m_defaultDepthImageExtent     = {};
    m_swapchainImages.clear();
    ++m_swapchainImageGeneration;
}

bool Device::InitOffscreenBackbuffer(VkExtent2D extent, VkFormat format, uint32_t imageCount)
{
    if(!m_offscreenBackbufferImages.empty() || extent.width == 0 || extent.height == 0 || format == VK_FORMAT_UNDEFINED
       || imageCount == 0 || m_frameContexts.empty())
    {
        SPARK_LOG_ERROR("Invalid offscreen backbuffer request.");
        return false;
    }

    const ImageCreateInfo imageCreateInfo{
        .format = format,
        .extent = extent,
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
    };
    std::vector<ImageHandle> images;
    images.reserve(imageCount);
    for(uint32_t i = 0; i < imageCount; ++i)
    {
        ImageHandle image = CreateImage(imageCreateInfo);
        if(!image || !image->IsValid())
        {
            SPARK_LOG_ERROR("Failed to create offscreen backbuffer image {}.", i);
            return false;
        }
        images.push_back(std::move(image));
    }

    m_offscreenBackbufferImages = std::move(images);
    m_offscreenBackbufferInitialized.assign(imageCount, false);
    m_offscreenBackbufferFormat = format;
    return true;
}

void Device::ShutdownOffscreenBackbuffer()
{
    WaitIdle();
    for(auto& frame : m_frameContexts)
    {
        frame->backbufferView = nullptr;
        frame->frameStarted   = false;
    }
    m_framebufferAllocator.Clear();
    m_defaultDepthImage.Reset();
    m_defaultDepthImageGeneration = 0;
    m_defaultDepthImageExtent     = {};
    m_offscreenBackbufferImages.clear();
    m_offscreenBackbufferInitialized.clear();
    m_offscreenBackbufferFormat = VK_FORMAT_UNDEFINED;
}

bool Device::BeginOffscreenFrame()
{
    if(m_offscreenBackbufferImages.empty())
        return false;

    auto&        frame = GetFrameContext();
    const size_t index = frame.frameContextIndex % m_offscreenBackbufferImages.size();
    ImageHandle& image = m_offscreenBackbufferImages[index];

    if(!m_offscreenBackbufferInitialized[index])
    {
        CommandBufferHandle cmd = AllocateCommandBuffer();
        if(!cmd)
            return false;

        const ImageBarrierInfo barrier{
            .srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            .srcAccessMask    = 0,
            .dstStageMask     = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            .dstAccessMask    = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
            .newLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
        };
        cmd->ImageBarrier(*image, barrier);
        if(!Submit(cmd))
            return false;

        m_offscreenBackbufferInitialized[index] = true;
    }

    SetOffscreenBackbufferView(image->GetView());
    return true;
}

bool Device::EndOffscreenFrame(CapturedFrame* capture)
{
    if(capture == nullptr)
        return FlushFrameSubmission();

    const FrameContext& frame = GetFrameContext();
    if(!frame.frameStarted || frame.backbufferView == nullptr)
    {
        SPARK_LOG_ERROR("Cannot capture a frame without a valid backbuffer.");
        return false;
    }

    const Image&     image      = frame.backbufferView->GetImage();
    const VkExtent2D extent     = image.GetExtent();
    const uint64_t   rowBytes   = static_cast<uint64_t>(extent.width) * 4U;
    const uint64_t   totalBytes = rowBytes * extent.height;
    if(totalBytes == 0 || totalBytes > (std::numeric_limits<size_t>::max)())
    {
        SPARK_LOG_ERROR("Capture size overflows the host address space.");
        return false;
    }

    BufferHandle readback = CreateBuffer({
        .size       = totalBytes,
        .usage      = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        .memoryType = BufferMemoryType::Readback,
    });
    if(!readback)
        return false;

    CommandBufferHandle cmd = AllocateCommandBuffer();
    if(!cmd)
        return false;

    const ImageBarrierInfo toTransfer{
        .srcStageMask     = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccessMask    = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
        .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
        .dstAccessMask    = VK_ACCESS_TRANSFER_READ_BIT,
        .oldLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    cmd->ImageBarrier(image, toTransfer);

    const VkBufferImageCopy region{
        .bufferOffset      = 0,
        .bufferRowLength   = 0,
        .bufferImageHeight = 0,
        .imageSubresource  = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .imageOffset       = {0, 0, 0},
        .imageExtent       = {extent.width, extent.height, 1},
    };
    cmd->CopyImageToBuffer(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, *readback, region);

    // BeginOffscreenFrame reuses initialized slots in color attachment layout.
    const ImageBarrierInfo toColor{
        .srcStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
        .srcAccessMask    = VK_ACCESS_TRANSFER_READ_BIT,
        .dstStageMask     = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dstAccessMask    = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
        .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .newLayout        = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    cmd->ImageBarrier(image, toColor);

    FenceHandle done;
    if(!Submit(cmd, &done) || !done || !done->WaitFence())
        return false;

    capture->width    = extent.width;
    capture->height   = extent.height;
    capture->format   = image.GetFormat();
    capture->rowPitch = static_cast<uint32_t>(rowBytes);
    capture->bytes.resize(static_cast<size_t>(totalBytes));
    return readback->ReadHostData(0, capture->bytes);
}

uint64_t Device::AllocateImageViewId()
{
    return m_nextImageViewId++;
}

void Device::SetSwapchainImageIndex(uint32_t index)
{
    auto& frame = GetFrameContext();
    SPARK_ASSERT(index < m_swapchainImages.size());
    SPARK_ASSERT(frame.renderAcquireSemaphore && frame.renderAcquireSemaphore->IsValid());
    SPARK_ASSERT(frame.swapchainImageView == nullptr && frame.swapchainFrameState == SwapchainFrameState::Idle
                 && !frame.renderFinishedSemaphore);
    frame.swapchainImageIndex = index;
    frame.swapchainImageView  = &m_swapchainImages[index]->GetView();
    frame.swapchainFrameState = SwapchainFrameState::AcquirePending;
    frame.backbufferView      = frame.swapchainImageView;
    frame.frameStarted        = true;
}

void Device::SetOffscreenBackbufferView(const ImageView& view)
{
    auto& frame          = GetFrameContext();
    frame.backbufferView = &view;
    frame.frameStarted   = true;
}

void Device::SetRenderFinishedSemaphore(SemaphoreHandle renderFinishedSemaphore)
{
    auto& frame = GetFrameContext();
    SPARK_ASSERT(renderFinishedSemaphore && renderFinishedSemaphore->IsValid());
    SPARK_ASSERT(!frame.renderFinishedSemaphore);
    frame.renderFinishedSemaphore = std::move(renderFinishedSemaphore);
}

bool Device::DrainPendingAcquire()
{
    auto& frame = GetFrameContext();
    if(frame.swapchainFrameState != SwapchainFrameState::AcquirePending || !frame.renderAcquireSemaphore
       || !frame.renderAcquireSemaphore->IsValid())
        return true;

    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("Graphics queue is not available for acquire drain.");
        return false;
    }

    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkSubmitInfo         submitInfo{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores    = &frame.renderAcquireSemaphore->GetSemaphore();
    submitInfo.pWaitDstStageMask  = &stage;
    const VkResult result         = vkQueueSubmit(graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed while draining acquire semaphore ({})", static_cast<int>(result));
        return false;
    }

    frame.swapchainFrameState = SwapchainFrameState::Idle;
    return true;
}

void Device::WaitIdle() const
{
    if(m_device == VK_NULL_HANDLE)
        return;

    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue != VK_NULL_HANDLE && vkQueueWaitIdle(graphicsQueue) != VK_SUCCESS)
        SPARK_LOG_ERROR("vkQueueWaitIdle failed.");
    if(vkDeviceWaitIdle(m_device) != VK_SUCCESS)
        SPARK_LOG_ERROR("vkDeviceWaitIdle failed.");
}

const ImageView& Device::GetBackbufferImageView() const
{
    const ImageView* view = GetFrameContext().backbufferView;
    SPARK_ASSERT(view != nullptr);
    return *view;
}

RenderPassInfo Device::GetBackbufferRenderPassInfo(BackbufferRenderPassType type)
{
    RenderPassInfo info{};
    if(type != BackbufferRenderPassType::ColorOnly && type != BackbufferRenderPassType::ColorDepth)
    {
        SPARK_LOG_ERROR("Invalid swapchain render pass type.");
        return info;
    }

    const FrameContext& frame = GetFrameContext();
    if(m_device == VK_NULL_HANDLE || !frame.frameStarted || frame.backbufferView == nullptr || !frame.backbufferView->IsValid())
    {
        SPARK_LOG_ERROR("Backbuffer render pass requested without a valid frame backbuffer.");
        return info;
    }

    const ImageView* color  = frame.backbufferView;
    const VkExtent2D extent = color->GetImage().GetExtent();
    if(extent.width == 0 || extent.height == 0)
    {
        SPARK_LOG_ERROR("Frame backbuffer has an invalid extent.");
        return info;
    }

    info.colorAttachments[0]      = color;
    info.colorAttachmentCount     = 1;
    info.colorAttachmentClearMask = 1;
    info.colorAttachmentStoreMask = 1;
    info.renderArea.extent        = extent;

    if(type == BackbufferRenderPassType::ColorDepth)
    {
        const ImageView* depth = GetOrCreateDefaultDepthAttachment(extent);
        if(depth == nullptr)
            return RenderPassInfo{};
        info.depthStencilAttachment = depth;
        info.depthStencilOps        = static_cast<uint32_t>(RenderPassDepthStencilOps::Clear);
        info.clearDepthStencilValue = {1.f, 0};
    }
    return info;
}

VkRenderPass Device::GetRenderPass(const RenderPassInfo& renderPassInfo)
{
    return RequestRenderPass(renderPassInfo).GetRenderPass();
}

const RenderPass& Device::RequestRenderPass(const RenderPassInfo& renderPassInfo)
{
    const Hash hash = RenderPass::CalculateHash(renderPassInfo);
    auto       it   = m_renderPasses.find(hash);
    if(it != m_renderPasses.end())
    {
        return *it->second;
    }

    auto renderPass = std::unique_ptr<RenderPass>(new RenderPass(*this, hash, renderPassInfo));
    return *m_renderPasses.emplace(hash, std::move(renderPass)).first->second;
}

const Framebuffer& Device::RequestFramebuffer(const RenderPassInfo& renderPassInfo)
{
    return m_framebufferAllocator.RequestFramebuffer(renderPassInfo);
}

GraphicsPipelineHandle Device::RequestGraphicsPipeline(const RenderPassInfo& renderPassInfo, const GraphicsPipelineDesc& pipelineDesc)
{
    const auto validSpirv = [](std::span<const uint32_t> spirv) { return spirv.size() >= 5 && spirv[0] == 0x07230203U; };
    if(m_device == VK_NULL_HANDLE || !validSpirv(pipelineDesc.vertexSpirv) || !validSpirv(pipelineDesc.fragmentSpirv)
       || pipelineDesc.vertexEntry.empty() || pipelineDesc.fragmentEntry.empty() || renderPassInfo.colorAttachmentCount > 1
       || !(renderPassInfo.colorAttachmentCount ? renderPassInfo.colorAttachments[0] : renderPassInfo.depthStencilAttachment)
       || pipelineDesc.topology != VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST
       || (pipelineDesc.depthWriteEnable && !pipelineDesc.depthTestEnable))
    {
        SPARK_LOG_ERROR("Invalid graphics pipeline request.");
        return nullptr;
    }

    const ImageView* depthView = renderPassInfo.depthStencilAttachment;
    if(depthView == nullptr && pipelineDesc.depthTestEnable)
    {
        SPARK_LOG_ERROR("Depth testing requires a depth/stencil attachment.");
        return nullptr;
    }

    for(const VkVertexInputAttributeDescription& attribute : pipelineDesc.vertexAttributes)
    {
        bool hasBinding = false;
        for(const VkVertexInputBindingDescription& binding : pipelineDesc.vertexBindings)
            hasBinding = hasBinding || binding.binding == attribute.binding;
        if(!hasBinding)
        {
            SPARK_LOG_ERROR("Vertex attribute references an undefined binding.");
            return nullptr;
        }
    }

    const auto* color = renderPassInfo.colorAttachmentCount ? renderPassInfo.colorAttachments[0] : nullptr;
    if(color
       && (!color->IsValid() || color->GetDevice() != this || !(color->GetImage().GetUsage() & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
           || color->GetImage().GetFormat() == VK_FORMAT_UNDEFINED))
    {
        SPARK_LOG_ERROR("Invalid pipeline color attachment.");
        return nullptr;
    }

    if(depthView != nullptr)
    {
        if(!depthView->IsValid() || depthView->GetDevice() != this || !IsDepthStencilFormat(depthView->GetImage().GetFormat())
           || (depthView->GetImage().GetUsage() & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0
           || (depthView->GetAspectMask() & VK_IMAGE_ASPECT_DEPTH_BIT) == 0)
        {
            SPARK_LOG_ERROR("Depth/stencil attachment is invalid or unusable for graphics pipeline rendering.");
            return nullptr;
        }
        const VkExtent2D colorExtent = (color ? color : depthView)->GetImage().GetExtent();
        const VkExtent2D depthExtent = depthView->GetImage().GetExtent();
        if(depthExtent.width != colorExtent.width || depthExtent.height != colorExtent.height)
        {
            SPARK_LOG_ERROR("Depth/stencil attachment extent does not match the color attachment.");
            return nullptr;
        }
    }

    const PipelineLayout* resolvedLayout = pipelineDesc.pipelineLayout;
    if(resolvedLayout == nullptr)
    {
        resolvedLayout = RequestPipelineLayout({});
    }
    else if(resolvedLayout->GetDevice() != this || !resolvedLayout->IsValid())
    {
        SPARK_LOG_ERROR("Pipeline layout does not belong to this device or is invalid.");
        return nullptr;
    }
    if(resolvedLayout == nullptr || !resolvedLayout->IsValid())
        return nullptr;

    const auto     counts            = CountPipelineDescriptors(resolvedLayout->GetSetLayouts());
    const uint32_t maxStageResources = m_context->GetPhysicalDeviceProperties().limits.maxPerStageResources;
    if(!CheckDescriptorLimit(counts.vertex.Total(), maxStageResources, "maxPerStageResources", "Vertex stage")
       || !CheckDescriptorLimit(counts.fragment.Total() + renderPassInfo.colorAttachmentCount, maxStageResources,
                                "maxPerStageResources", "Fragment stage"))
        return nullptr;

    Hasher combinedHasher;
    combinedHasher.U64(GraphicsPipeline::CalculateGraphicsPipelineHash(renderPassInfo, pipelineDesc));
    combinedHasher.U64(reinterpret_cast<uint64_t>(resolvedLayout->GetLayout()));
    const Hash hash = combinedHasher.GetHash();
    const auto it   = m_graphicsPipelines.find(hash);
    if(it != m_graphicsPipelines.end())
    {
        for(const GraphicsPipelineHandle& cached : it->second)
        {
            if(cached->Matches(pipelineDesc, renderPassInfo, resolvedLayout->GetLayout()))
                return cached;
        }
    }

    SPARK_PROFILE_SCOPE("Device::CreateGraphicsPipeline");

    const RenderPass& renderPass = RequestRenderPass(renderPassInfo);
    if(renderPass.GetRenderPass() == VK_NULL_HANDLE)
        return nullptr;

    const VkShaderModuleCreateInfo vertexModuleInfo{
        .sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = pipelineDesc.vertexSpirv.size() * sizeof(uint32_t),
        .pCode    = pipelineDesc.vertexSpirv.data(),
    };
    VkShaderModule vertexModule = VK_NULL_HANDLE;
    VkResult       result       = vkCreateShaderModule(m_device, &vertexModuleInfo, nullptr, &vertexModule);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateShaderModule failed for vertex shader ({})", static_cast<int>(result));
        return nullptr;
    }

    const VkShaderModuleCreateInfo fragmentModuleInfo{
        .sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = pipelineDesc.fragmentSpirv.size() * sizeof(uint32_t),
        .pCode    = pipelineDesc.fragmentSpirv.data(),
    };
    VkShaderModule fragmentModule = VK_NULL_HANDLE;
    result                        = vkCreateShaderModule(m_device, &fragmentModuleInfo, nullptr, &fragmentModule);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateShaderModule failed for fragment shader ({})", static_cast<int>(result));
        vkDestroyShaderModule(m_device, vertexModule, nullptr);
        return nullptr;
    }

    const std::string                     vertexEntry(pipelineDesc.vertexEntry);
    const std::string                     fragmentEntry(pipelineDesc.fragmentEntry);
    const VkPipelineShaderStageCreateInfo shaderStages[2]{
        {.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage  = VK_SHADER_STAGE_VERTEX_BIT,
         .module = vertexModule,
         .pName  = vertexEntry.c_str()},
        {.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
         .stage  = VK_SHADER_STAGE_FRAGMENT_BIT,
         .module = fragmentModule,
         .pName  = fragmentEntry.c_str()},
    };
    const VkPipelineVertexInputStateCreateInfo vertexInputInfo{
        .sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount   = static_cast<uint32_t>(pipelineDesc.vertexBindings.size()),
        .pVertexBindingDescriptions      = pipelineDesc.vertexBindings.data(),
        .vertexAttributeDescriptionCount = static_cast<uint32_t>(pipelineDesc.vertexAttributes.size()),
        .pVertexAttributeDescriptions    = pipelineDesc.vertexAttributes.data(),
    };
    const VkPipelineInputAssemblyStateCreateInfo inputAssemblyInfo{
        .sType                  = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology               = pipelineDesc.topology,
        .primitiveRestartEnable = VK_FALSE,
    };
    const VkPipelineViewportStateCreateInfo viewportInfo{
        .sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount  = 1,
    };
    const VkPipelineRasterizationStateCreateInfo rasterizationInfo{
        .sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode    = pipelineDesc.cullMode,
        .frontFace   = pipelineDesc.frontFace,
        .lineWidth   = 1.0F,
    };
    const VkPipelineMultisampleStateCreateInfo multisampleInfo{
        .sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    const VkPipelineDepthStencilStateCreateInfo depthStencilInfo{
        .sType                 = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
        .depthTestEnable       = pipelineDesc.depthTestEnable ? VK_TRUE : VK_FALSE,
        .depthWriteEnable      = pipelineDesc.depthWriteEnable ? VK_TRUE : VK_FALSE,
        .depthCompareOp        = pipelineDesc.depthTestEnable ? pipelineDesc.depthCompareOp : VK_COMPARE_OP_LESS,
        .depthBoundsTestEnable = VK_FALSE,
        .stencilTestEnable     = VK_FALSE,
    };
    const VkPipelineColorBlendAttachmentState blendAttachment{
        .blendEnable = VK_FALSE,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    const VkPipelineColorBlendStateCreateInfo colorBlendInfo{
        .sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = renderPassInfo.colorAttachmentCount,
        .pAttachments    = &blendAttachment,
    };
    const VkDynamicState                   dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    const VkPipelineDynamicStateCreateInfo dynamicStateInfo{
        .sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates    = dynamicStates,
    };

    const VkGraphicsPipelineCreateInfo pipelineCreateInfo{
        .sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount          = 2,
        .pStages             = shaderStages,
        .pVertexInputState   = &vertexInputInfo,
        .pInputAssemblyState = &inputAssemblyInfo,
        .pViewportState      = &viewportInfo,
        .pRasterizationState = &rasterizationInfo,
        .pMultisampleState   = &multisampleInfo,
        .pDepthStencilState  = &depthStencilInfo,
        .pColorBlendState    = &colorBlendInfo,
        .pDynamicState       = &dynamicStateInfo,
        .layout              = resolvedLayout->GetLayout(),
        .renderPass          = renderPass.GetRenderPass(),
        .subpass             = 0,
    };

    VkPipeline pipeline = VK_NULL_HANDLE;
    result = vkCreateGraphicsPipelines(m_device, VK_NULL_HANDLE, 1, &pipelineCreateInfo, nullptr, &pipeline);
    vkDestroyShaderModule(m_device, vertexModule, nullptr);
    vkDestroyShaderModule(m_device, fragmentModule, nullptr);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateGraphicsPipelines failed ({})", static_cast<int>(result));
        return nullptr;
    }

    GraphicsPipelineHandle newPipeline(new GraphicsPipeline(*this, pipeline, pipelineDesc, renderPassInfo, resolvedLayout));
    m_graphicsPipelines[hash].push_back(newPipeline);
    return newPipeline;
}

CommandBufferHandle Device::AllocateCommandBuffer(CommandBufferType commandBufferType) const
{
    if(!GetFrameContext().ready || commandBufferType != CommandBufferType::Generic)
        return nullptr;

    auto& pool   = GetFrameContext().commandPools[static_cast<size_t>(QueueType::Graphics)];
    auto  handle = pool.AllocateCommandBuffer();
    if(!handle || !handle->Begin())
        return nullptr;

    handle->SetFrameId(m_frameId);
    return handle;
}

FenceHandle Device::CreateFence()
{
    const VkFenceCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence                 fence  = VK_NULL_HANDLE;
    const VkResult          result = vkCreateFence(m_device, &createInfo, nullptr, &fence);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateFence failed ({})", static_cast<int>(result));
        return {};
    }
    return FenceHandle(new Fence(*this, fence));
}

bool Device::EnqueueCommandBuffer(CommandBufferHandle& cmd)
{
    FrameContext& frame              = GetFrameContext();
    const bool    closedForSwapchain = frame.swapchainFrameState == SwapchainFrameState::GraphicsSubmitted
                                       || frame.swapchainFrameState == SwapchainFrameState::Presented;
    if(!frame.ready || closedForSwapchain || !cmd || cmd->m_device != this || cmd->m_frameId != m_frameId
       || !cmd->m_recording || cmd->m_renderPassOpen)
    {
        SPARK_LOG_ERROR("Invalid command buffer submission.");
        return false;
    }

    if(!cmd->End())
        return false;

    frame.pendingCommands.push_back(std::move(cmd));
    return true;
}

bool Device::Submit(CommandBufferHandle& cmd, FenceHandle* fence)
{
    if(fence != nullptr && *fence)
    {
        SPARK_LOG_ERROR("Submit completion fence handle must be empty.");
        return false;
    }

    if(!EnqueueCommandBuffer(cmd))
        return false;

    if(fence == nullptr)
        return true;

    return FlushGraphicsQueue(fence);
}

bool Device::FlushFrameSubmission()
{
    return FlushGraphicsQueue(nullptr);
}

bool Device::HasSubmittedSwapchainWork() const
{
    const SwapchainFrameState state = GetFrameContext().swapchainFrameState;
    return state == SwapchainFrameState::GraphicsSubmitted || state == SwapchainFrameState::Presented;
}

void Device::MarkSwapchainPresented() const
{
    FrameContext& frame = GetFrameContext();
    SPARK_ASSERT(frame.swapchainFrameState == SwapchainFrameState::GraphicsSubmitted);
    frame.swapchainFrameState = SwapchainFrameState::Presented;
}

bool Device::FlushGraphicsQueue(FenceHandle* completion)
{
    SPARK_PROFILE_SCOPE("Device::FlushGraphicsQueue");
    FrameContext& frame = GetFrameContext();
    if(frame.pendingCommands.empty())
        return true;

    const size_t commandCount    = frame.pendingCommands.size();
    size_t       backbufferCount = 0;
    for(const CommandBufferHandle& command : frame.pendingCommands)
    {
        if(command->GetSwapchainStageFlags() != 0)
            ++backbufferCount;
    }
    const bool hasBackbuffer = backbufferCount > 0;
    if(backbufferCount > 1 || (hasBackbuffer && frame.pendingCommands.back()->GetSwapchainStageFlags() == 0))
    {
        SPARK_LOG_ERROR("Backbuffer command buffer must be unique and last in the submission.");
        return false;
    }

    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("Graphics queue is not available.");
        return false;
    }

    if(hasBackbuffer
       && (frame.swapchainFrameState != SwapchainFrameState::AcquirePending || !frame.renderAcquireSemaphore
           || !frame.renderAcquireSemaphore->IsValid() || !frame.renderFinishedSemaphore
           || !frame.renderFinishedSemaphore->IsValid()))
    {
        SPARK_LOG_ERROR("Swapchain synchronization is not available for submission.");
        return false;
    }

    const bool  usesFrameFence = completion == nullptr;
    FenceHandle earlyFence;
    VkFence     fence = VK_NULL_HANDLE;
    if(usesFrameFence)
    {
        if(!frame.fence || !frame.fence->IsValid() || frame.pending)
        {
            SPARK_LOG_ERROR("Frame fence is not available.");
            return false;
        }
        fence = frame.fence->GetFence();
    }
    else
    {
        earlyFence = CreateFence();
        if(!earlyFence || !earlyFence->IsValid())
            return false;
        frame.earlyFences.reserve(frame.earlyFences.size() + 1);
        fence = earlyFence->GetFence();
    }

    std::vector<VkCommandBuffer> commandBuffers;
    commandBuffers.reserve(commandCount);
    for(const CommandBufferHandle& command : frame.pendingCommands)
        commandBuffers.push_back(command->GetCommandBuffer());

    VkSubmitInfo         submitInfos[2]{};
    uint32_t             submitCount     = 0;
    VkPipelineStageFlags waitStage       = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphore          waitSemaphore   = VK_NULL_HANDLE;
    VkSemaphore          signalSemaphore = VK_NULL_HANDLE;
    if(!hasBackbuffer)
    {
        submitInfos[submitCount++] = VkSubmitInfo{
            .sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .commandBufferCount = static_cast<uint32_t>(commandCount),
            .pCommandBuffers    = commandBuffers.data(),
        };
    }
    else
    {
        waitStage                   = frame.pendingCommands.back()->GetSwapchainStageFlags();
        waitSemaphore               = frame.renderAcquireSemaphore->GetSemaphore();
        signalSemaphore             = frame.renderFinishedSemaphore->GetSemaphore();
        const uint32_t leadingCount = static_cast<uint32_t>(commandCount - 1);
        if(leadingCount > 0)
        {
            submitInfos[submitCount++] = VkSubmitInfo{
                .sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                .commandBufferCount = leadingCount,
                .pCommandBuffers    = commandBuffers.data(),
            };
        }
        submitInfos[submitCount++] = VkSubmitInfo{
            .sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO,
            .waitSemaphoreCount   = 1,
            .pWaitSemaphores      = &waitSemaphore,
            .pWaitDstStageMask    = &waitStage,
            .commandBufferCount   = 1,
            .pCommandBuffers      = &commandBuffers.back(),
            .signalSemaphoreCount = 1,
            .pSignalSemaphores    = &signalSemaphore,
        };
    }

    const VkResult result = vkQueueSubmit(graphicsQueue, submitCount, submitInfos, fence);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed ({})", static_cast<int>(result));
        return false;
    }

    if(usesFrameFence)
    {
        frame.pending = true;
    }
    else
    {
        frame.earlyFences.push_back(earlyFence);
        *completion = earlyFence;
    }

    if(hasBackbuffer)
    {
        frame.swapchainFrameState = SwapchainFrameState::GraphicsSubmitted;
        frame.swapchainImageIndex = UINT32_MAX;
        frame.swapchainImageView  = nullptr;
        frame.renderFinishedSemaphore.Reset();
    }

    frame.pendingCommands.clear();
    return true;
}

Device::FrameContext::FrameContext(Device* device, uint32_t frameContextIndex)
    : device(*device)
    , frameContextIndex(frameContextIndex)
    , commandPools{CommandPool(*device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Graphics)]),
                   CommandPool(*device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Compute)]),
                   CommandPool(*device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Transfer)])}
    , fence(device->CreateFence())
    , renderAcquireSemaphore(device->CreateSemaphore({.semaphoreType = VK_SEMAPHORE_TYPE_BINARY_KHR}))
{
}

bool Device::FrameContext::IsValid() const
{
    for(const CommandPool& commandPool : commandPools)
    {
        if(!commandPool.IsValid())
            return false;
    }
    return fence && fence->IsValid() && renderAcquireSemaphore && renderAcquireSemaphore->IsValid();
}

Device::FrameContext::~FrameContext()
{
    if(pending && fence && !fence->WaitFence())
        SPARK_LOG_ERROR("Failed to wait for frame fence during cleanup.");
    for(const FenceHandle& earlyFence : earlyFences)
    {
        if(earlyFence && !earlyFence->WaitFence())
            SPARK_LOG_ERROR("Failed to wait for submission fence during cleanup.");
    }
}

bool Device::FrameContext::Begin()
{
    if(!fence || !fence->IsValid())
        return false;

    if(pending)
    {
        {
            SPARK_PROFILE_SCOPE("Device::WaitFrameFence");
            if(!fence->WaitFence())
                return false;
        }
        pending = false;
        if(!fence->ResetFence())
            return false;
    }

    for(const FenceHandle& earlyFence : earlyFences)
    {
        if(!earlyFence || !earlyFence->WaitFence())
            return false;
    }
    earlyFences.clear();
    pendingCommands.clear();

    swapchainFrameState = SwapchainFrameState::Idle;
    swapchainImageIndex = UINT32_MAX;
    swapchainImageView  = nullptr;
    backbufferView      = nullptr;
    frameStarted        = false;
    renderFinishedSemaphore.Reset();
    return commandPools[static_cast<uint8_t>(QueueType::Graphics)].Reset();
}

Device::FrameContext& Device::GetFrameContext() const
{
    SPARK_ASSERT(m_frameContextIndex < m_frameContexts.size());
    SPARK_ASSERT(m_frameContexts[m_frameContextIndex]);
    return *m_frameContexts[m_frameContextIndex];
}

}  // namespace spark::rhi
