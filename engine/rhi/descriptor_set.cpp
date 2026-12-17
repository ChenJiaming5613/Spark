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
namespace {

bool EqualPushConstantRanges(std::span<const VkPushConstantRange> lhs, std::span<const VkPushConstantRange> rhs)
{
    return std::ranges::equal(lhs, rhs, [](const VkPushConstantRange& a, const VkPushConstantRange& b) {
        return a.stageFlags == b.stageFlags && a.offset == b.offset && a.size == b.size;
    });
}

}  // namespace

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

uint32_t PipelineLayout::GetDescriptorSetCount() const
{
    return static_cast<uint32_t>(m_setLayouts.size());
}

uint32_t PipelineLayout::GetCompatibleSetCount(const PipelineLayout& other) const
{
    if(this == &other)
        return GetDescriptorSetCount();
    if(m_device != other.m_device || !EqualPushConstantRanges(m_pushConstantRanges, other.m_pushConstantRanges))
        return 0;

    const uint32_t limit = std::min(GetDescriptorSetCount(), other.GetDescriptorSetCount());
    uint32_t       count = 0;
    while(count < limit && m_setLayouts[count] == other.m_setLayouts[count])
        ++count;
    return count;
}

bool PipelineLayout::Matches(std::span<const DescriptorSetLayout* const> setLayouts,
                             std::span<const VkPushConstantRange>        pushConstantRanges) const
{
    return std::ranges::equal(m_setLayouts, setLayouts) && EqualPushConstantRanges(m_pushConstantRanges, pushConstantRanges);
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

bool DescriptorSet::CanWrite(VkDescriptorType type, uint32_t binding, uint32_t arrayElement) const
{
    const auto* bindingInfo = m_layout ? m_layout->FindBinding(binding) : nullptr;
    if(m_set == VK_NULL_HANDLE || m_device == nullptr || m_frozen || bindingInfo == nullptr
       || bindingInfo->descriptorType != type || arrayElement >= bindingInfo->descriptorCount)
    {
        SPARK_LOG_ERROR("Descriptor type {} at binding {}, element {} is frozen, invalid, or incompatible with the layout.",
                        static_cast<int>(type), binding, arrayElement);
        return false;
    }
    return true;
}

bool DescriptorSet::WriteCombinedImageSampler(uint32_t binding, const ImageView& view, const Sampler& sampler, VkImageLayout imageLayout, uint32_t arrayElement)
{
    return WriteImage(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, binding, arrayElement, &view, &sampler, imageLayout);
}

bool DescriptorSet::WriteSampledImage(uint32_t binding, const ImageView& view, VkImageLayout imageLayout, uint32_t arrayElement)
{
    return WriteImage(VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, binding, arrayElement, &view, nullptr, imageLayout);
}

bool DescriptorSet::WriteSampler(uint32_t binding, const Sampler& sampler, uint32_t arrayElement)
{
    return WriteImage(VK_DESCRIPTOR_TYPE_SAMPLER, binding, arrayElement, nullptr, &sampler, VK_IMAGE_LAYOUT_UNDEFINED);
}

bool DescriptorSet::WriteImage(VkDescriptorType type, uint32_t binding, uint32_t arrayElement, const ImageView* view, const Sampler* sampler, VkImageLayout imageLayout)
{
    if(!CanWrite(type, binding, arrayElement))
        return false;

    VkDescriptorImageInfo imageInfo{};
    if(view != nullptr)
    {
        if(imageLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL || !view->IsValid() || view->GetDevice() != m_device
           || (view->GetImage().GetUsage() & VK_IMAGE_USAGE_SAMPLED_BIT) == 0)
        {
            SPARK_LOG_ERROR("Descriptor type {} at binding {}, element {} requires a local sampled image in SHADER_READ_ONLY_OPTIMAL.",
                            static_cast<int>(type), binding, arrayElement);
            return false;
        }
        imageInfo.imageView   = view->GetView();
        imageInfo.imageLayout = imageLayout;
    }
    if(sampler != nullptr)
    {
        if(!sampler->IsValid() || sampler->GetDevice() != m_device)
        {
            SPARK_LOG_ERROR("Descriptor type {} at binding {}, element {} requires a valid sampler from this Device.",
                            static_cast<int>(type), binding, arrayElement);
            return false;
        }
        imageInfo.sampler = sampler->GetSampler();
    }
    const VkWriteDescriptorSet write{
        .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet          = m_set,
        .dstBinding      = binding,
        .dstArrayElement = arrayElement,
        .descriptorCount = 1,
        .descriptorType  = type,
        .pImageInfo      = &imageInfo,
    };
    vkUpdateDescriptorSets(m_device->GetDevice(), 1, &write, 0, nullptr);
    MarkWrittenElement(binding, arrayElement);
    return true;
}

bool DescriptorSet::WriteUniformBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement)
{
    return WriteBuffer(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, binding, buffer, offset, range, arrayElement);
}

bool DescriptorSet::WriteStorageBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement)
{
    return WriteBuffer(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, binding, buffer, offset, range, arrayElement);
}

bool DescriptorSet::WriteDynamicStorageBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement)
{
    return range != VK_WHOLE_SIZE
           && WriteBuffer(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, binding, buffer, offset, range, arrayElement);
}

bool DescriptorSet::ValidateDynamicOffsets(std::span<const uint32_t> offsets) const
{
    size_t     index     = 0;
    const auto alignment = m_device->GetMinStorageBufferOffsetAlignment();
    for(const auto& state : m_bindingWrites)
        for(const auto& entry : state.dynamicRanges)
        {
            if(index >= offsets.size())
                return false;
            const auto offset = offsets[index++];
            if(offset % alignment || offset > entry.bufferSize - entry.offset - entry.range)
                return false;
        }
    return index == offsets.size();
}

bool DescriptorSet::WriteBuffer(VkDescriptorType type, uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement)
{
    if(!CanWrite(type, binding, arrayElement))
        return false;

    const VkBufferUsageFlags usage = type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT :
                                                                                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if(!buffer.IsValid() || buffer.GetDevice() != m_device || (buffer.GetUsage() & usage) == 0)
    {
        SPARK_LOG_ERROR("Descriptor type {} at binding {}, element {} requires a valid local buffer with usage {}.",
                        static_cast<int>(type), binding, arrayElement, usage);
        return false;
    }

    if(!m_device->ValidateBufferDescriptorRange(type, buffer.GetSize(), offset, range))
    {
        SPARK_LOG_ERROR("Descriptor type {} at binding {}, element {} has an invalid buffer range.",
                        static_cast<int>(type), binding, arrayElement);
        return false;
    }

    if(type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC)
    {
        auto& entries = m_bindingWrites[binding].dynamicRanges;
        entries.resize(m_layout->FindBinding(binding)->descriptorCount);
        entries[arrayElement] = {offset, range, buffer.GetSize()};
    }
    const VkDescriptorBufferInfo bufferInfo{
        .buffer = buffer.GetBuffer(),
        .offset = offset,
        .range  = range,
    };
    const VkWriteDescriptorSet write{
        .sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet          = m_set,
        .dstBinding      = binding,
        .dstArrayElement = arrayElement,
        .descriptorCount = 1,
        .descriptorType  = type,
        .pBufferInfo     = &bufferInfo,
    };
    vkUpdateDescriptorSets(m_device->GetDevice(), 1, &write, 0, nullptr);
    MarkWrittenElement(binding, arrayElement);
    return true;
}

}  // namespace spark::rhi
