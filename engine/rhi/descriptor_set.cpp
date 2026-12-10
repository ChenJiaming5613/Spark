#include "descriptor_set.h"

#include <utility>

#include "buffer.h"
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

DescriptorSet::DescriptorSet(Device& device, VkDescriptorSet set, VkDescriptorPool pool, const DescriptorSetLayout* layout)
    : m_device(&device)
    , m_set(set)
    , m_pool(pool)
    , m_layout(layout)
{
    if(layout != nullptr)
        m_writtenBindings.resize(layout->GetBindings().size(), false);
}

void DescriptorSet::Release()
{
    if(m_device != nullptr && m_pool != VK_NULL_HANDLE && m_set != VK_NULL_HANDLE)
    {
        vkFreeDescriptorSets(m_device->GetDevice(), m_pool, 1, &m_set);
    }
    m_set  = VK_NULL_HANDLE;
    m_pool = VK_NULL_HANDLE;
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
    return binding < m_writtenBindings.size() && m_writtenBindings[binding];
}

bool DescriptorSet::WriteCombinedImageSampler(uint32_t binding, const ImageView& view, const Sampler& sampler, VkImageLayout imageLayout)
{
    const VkDescriptorSetLayoutBinding* bindingInfo = m_layout != nullptr ? m_layout->FindBinding(binding) : nullptr;
    if(m_set == VK_NULL_HANDLE || m_device == nullptr || m_frozen || bindingInfo == nullptr
       || bindingInfo->descriptorType != VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER || bindingInfo->descriptorCount != 1
       || imageLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL || !view.IsValid() || view.GetDevice() != m_device
       || !sampler.IsValid() || sampler.GetDevice() != m_device || (view.GetImage().GetUsage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0)
    {
        SPARK_LOG_ERROR("Invalid combined image sampler descriptor write.");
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
        .dstArrayElement = 0,
        .descriptorCount = 1,
        .descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        .pImageInfo      = &imageInfo,
    };
    vkUpdateDescriptorSets(m_device->GetDevice(), 1, &write, 0, nullptr);

    if(binding >= m_writtenBindings.size())
        m_writtenBindings.resize(binding + 1, false);
    m_writtenBindings[binding] = true;
    return true;
}

bool DescriptorSet::WriteUniformBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range)
{
    const VkDescriptorSetLayoutBinding* bindingInfo = m_layout != nullptr ? m_layout->FindBinding(binding) : nullptr;
    if(m_set == VK_NULL_HANDLE || m_device == nullptr || m_frozen || bindingInfo == nullptr
       || bindingInfo->descriptorType != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER || bindingInfo->descriptorCount != 1
       || !buffer.IsValid() || buffer.GetDevice() != m_device || (buffer.GetUsage() & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) == 0)
    {
        SPARK_LOG_ERROR("Invalid uniform buffer descriptor write.");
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
        .dstArrayElement = 0,
        .descriptorCount = 1,
        .descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
        .pBufferInfo     = &bufferInfo,
    };
    vkUpdateDescriptorSets(m_device->GetDevice(), 1, &write, 0, nullptr);

    if(binding >= m_writtenBindings.size())
        m_writtenBindings.resize(binding + 1, false);
    m_writtenBindings[binding] = true;
    return true;
}

}  // namespace spark::rhi
