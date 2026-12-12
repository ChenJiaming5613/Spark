#include "descriptor_set.h"

#include <algorithm>
#include <utility>

#include "buffer.h"
#include "descriptor_set_allocator.h"
#include "device.h"
#include "image.h"
#include "sampler.h"
#include "base/log.h"

namespace spark::rhi {

DescriptorSetLayout::DescriptorSetLayout(Device& device, VkDescriptorSetLayout layout, std::vector<VkDescriptorSetLayoutBinding> bindings)
    : m_device(&device)
    , m_layout(layout)
    , m_bindings(std::move(bindings))
{
}

DescriptorSetLayout::~DescriptorSetLayout()
{
    if(m_device != nullptr && m_layout != VK_NULL_HANDLE)
    {
        vkDestroyDescriptorSetLayout(m_device->GetDevice(), m_layout, nullptr);
    }
}

bool DescriptorSetLayout::Matches(std::span<const VkDescriptorSetLayoutBinding> bindings) const
{
    if(m_bindings.size() != bindings.size())
        return false;

    for(size_t i = 0; i < m_bindings.size(); ++i)
    {
        const VkDescriptorSetLayoutBinding& lhs = m_bindings[i];
        const VkDescriptorSetLayoutBinding& rhs = bindings[i];
        if(lhs.binding != rhs.binding || lhs.descriptorType != rhs.descriptorType
           || lhs.descriptorCount != rhs.descriptorCount || lhs.stageFlags != rhs.stageFlags)
            return false;
    }
    return true;
}

const VkDescriptorSetLayoutBinding* DescriptorSetLayout::FindBinding(uint32_t binding) const
{
    for(const VkDescriptorSetLayoutBinding& entry : m_bindings)
    {
        if(entry.binding == binding)
            return &entry;
    }
    return nullptr;
}

PipelineLayout::PipelineLayout(Device&                                 device,
                               VkPipelineLayout                        layout,
                               std::vector<const DescriptorSetLayout*> setLayouts,
                               std::vector<VkPushConstantRange>        pushConstantRanges)
    : m_device(&device)
    , m_layout(layout)
    , m_setLayouts(std::move(setLayouts))
    , m_pushConstantRanges(std::move(pushConstantRanges))
{
}

PipelineLayout::~PipelineLayout()
{
    if(m_device != nullptr && m_layout != VK_NULL_HANDLE)
    {
        vkDestroyPipelineLayout(m_device->GetDevice(), m_layout, nullptr);
    }
}

bool PipelineLayout::Matches(std::span<const DescriptorSetLayout* const> setLayouts,
                             std::span<const VkPushConstantRange>        pushConstantRanges) const
{
    if(m_setLayouts.size() != setLayouts.size() || m_pushConstantRanges.size() != pushConstantRanges.size())
        return false;

    for(size_t i = 0; i < m_setLayouts.size(); ++i)
    {
        if(m_setLayouts[i] != setLayouts[i])
            return false;
    }
    for(size_t i = 0; i < m_pushConstantRanges.size(); ++i)
    {
        const VkPushConstantRange& owned = m_pushConstantRanges[i];
        const VkPushConstantRange& input = pushConstantRanges[i];
        if(owned.stageFlags != input.stageFlags || owned.offset != input.offset || owned.size != input.size)
            return false;
    }
    return true;
}

DescriptorSet::DescriptorSet(Device& device, const DescriptorSetLayout& layout, DescriptorSetAllocator& allocator)
    : m_device(&device)
    , m_layout(&layout)
    , m_allocator(&allocator)
{
    const auto& bindings = layout.GetBindings();
    const auto  last     = std::ranges::max_element(bindings, {}, &VkDescriptorSetLayoutBinding::binding);
    if(last == bindings.end())
        return;

    m_bindingWrites.resize(last->binding + 1);
    for(const auto& binding : bindings)
    {
        auto& state = m_bindingWrites[binding.binding];
        state.writtenElements.resize(binding.descriptorCount, false);
        state.remaining = binding.descriptorCount;
    }
}

void DescriptorSet::Release() noexcept
{
    if(m_set != VK_NULL_HANDLE)
        m_allocator->Free(m_blockIndex, m_set);
    m_set = VK_NULL_HANDLE;
}

void DescriptorSetDeleter::operator()(DescriptorSet* set) const
{
    if(set != nullptr)
    {
        set->Release();
        delete set;
    }
}

bool DescriptorSet::HasWrittenBinding(uint32_t binding) const
{
    return binding < m_bindingWrites.size() && !m_bindingWrites[binding].writtenElements.empty()
           && m_bindingWrites[binding].remaining == 0;
}

void DescriptorSet::MarkWrittenElement(uint32_t binding, uint32_t arrayElement)
{
    auto& state = m_bindingWrites[binding];
    if(!state.writtenElements[arrayElement])
    {
        state.writtenElements[arrayElement] = true;
        --state.remaining;
    }
}

bool DescriptorSet::WriteCombinedImageSampler(uint32_t binding, const ImageView& view, const Sampler& sampler, VkImageLayout imageLayout, uint32_t arrayElement)
{
    const VkDescriptorSetLayoutBinding* bindingInfo = m_layout != nullptr ? m_layout->FindBinding(binding) : nullptr;
    if(m_set == VK_NULL_HANDLE || m_device == nullptr || m_frozen || bindingInfo == nullptr
       || bindingInfo->descriptorType != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER || arrayElement >= bindingInfo->descriptorCount
       || imageLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL || !view.IsValid() || view.GetDevice() != m_device
       || !sampler.IsValid() || sampler.GetDevice() != m_device || (view.GetImage().GetUsage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0)
    {
        SPARK_LOG_ERROR("Invalid combined image sampler descriptor write at binding {}, element {}.", binding, arrayElement);
        return false;
    }

    const VkDescriptorImageInfo imageInfo{
        .sampler     = sampler.GetSampler(),
        .imageView   = view.GetView(),
        .imageLayout = imageLayout,
    };
    const VkWriteDescriptorSet write{
        .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet          = m_set,
        .dstBinding      = binding,
        .dstArrayElement = arrayElement,
        .descriptorCount = 1,
        .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo      = &imageInfo,
    };
    vkUpdateDescriptorSets(m_device->GetDevice(), 1, &write, 0, nullptr);

    MarkWrittenElement(binding, arrayElement);
    return true;
}

bool DescriptorSet::WriteUniformBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement)
{
    const VkDescriptorSetLayoutBinding* bindingInfo = m_layout != nullptr ? m_layout->FindBinding(binding) : nullptr;
    if(m_set == VK_NULL_HANDLE || m_device == nullptr || m_frozen || bindingInfo == nullptr
       || bindingInfo->descriptorType != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER || arrayElement >= bindingInfo->descriptorCount
       || !buffer.IsValid() || buffer.GetDevice() != m_device || (buffer.GetUsage() & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) == 0)
    {
        SPARK_LOG_ERROR("Invalid uniform buffer descriptor write at binding {}, element {}.", binding, arrayElement);
        return false;
    }

    VkDeviceSize resolvedRange = range;
    if(!m_device->ValidateUniformBufferRange(buffer.GetSize(), offset, resolvedRange))
        return false;

    const VkDescriptorBufferInfo bufferInfo{
        .buffer = buffer.GetBuffer(),
        .offset = offset,
        .range  = resolvedRange,
    };
    const VkWriteDescriptorSet write{
        .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet          = m_set,
        .dstBinding      = binding,
        .dstArrayElement = arrayElement,
        .descriptorCount = 1,
        .descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .pBufferInfo     = &bufferInfo,
    };
    vkUpdateDescriptorSets(m_device->GetDevice(), 1, &write, 0, nullptr);

    MarkWrittenElement(binding, arrayElement);
    return true;
}

}  // namespace spark::rhi
