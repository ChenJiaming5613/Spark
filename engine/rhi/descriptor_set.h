#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include <volk.h>
#include "base/intrusive.h"

namespace spark::rhi {

inline constexpr uint32_t MaxDescriptorSetCount = 4;

class Buffer;
class DescriptorSet;
class DescriptorSetAllocator;
class Device;
class ImageView;
class Sampler;

class DescriptorSetLayout
{
public:
    ~DescriptorSetLayout();

    bool                                             IsValid() const { return m_layout != VK_NULL_HANDLE; }
    VkDescriptorSetLayout                            GetLayout() const { return m_layout; }
    Device*                                          GetDevice() const { return m_device; }
    const std::vector<VkDescriptorSetLayoutBinding>& GetBindings() const { return m_bindings; }
    bool                                Matches(std::span<const VkDescriptorSetLayoutBinding> bindings) const;
    const VkDescriptorSetLayoutBinding* FindBinding(uint32_t binding) const;

private:
    friend class Device;

    DescriptorSetLayout(Device& device, VkDescriptorSetLayout layout, std::vector<VkDescriptorSetLayoutBinding> bindings);

    Device*                                   m_device = nullptr;
    VkDescriptorSetLayout                     m_layout = VK_NULL_HANDLE;
    std::vector<VkDescriptorSetLayoutBinding> m_bindings;
};

class PipelineLayout
{
public:
    ~PipelineLayout();

    bool                       IsValid() const { return m_layout != VK_NULL_HANDLE; }
    VkPipelineLayout           GetLayout() const { return m_layout; }
    Device*                    GetDevice() const { return m_device; }
    const DescriptorSetLayout* GetDescriptorSetLayout(uint32_t index) const
    {
        return index < m_setLayouts.size() ? m_setLayouts[index] : nullptr;
    }
    const std::vector<const DescriptorSetLayout*>& GetSetLayouts() const { return m_setLayouts; }
    const std::vector<VkPushConstantRange>&        GetPushConstantRanges() const { return m_pushConstantRanges; }
    uint32_t                                       GetDescriptorSetCount() const;
    uint32_t                                       GetCompatibleSetCount(const PipelineLayout& other) const;
    bool Matches(std::span<const DescriptorSetLayout* const> setLayouts, std::span<const VkPushConstantRange> pushConstantRanges) const;

private:
    friend class Device;

    PipelineLayout(Device&                                 device,
                   VkPipelineLayout                        layout,
                   std::vector<const DescriptorSetLayout*> setLayouts,
                   std::vector<VkPushConstantRange>        pushConstantRanges);

    Device*                                 m_device = nullptr;
    VkPipelineLayout                        m_layout = VK_NULL_HANDLE;
    std::vector<const DescriptorSetLayout*> m_setLayouts;
    std::vector<VkPushConstantRange>        m_pushConstantRanges;
};

struct DescriptorSetDeleter
{
    void operator()(DescriptorSet* set) const;
};

class DescriptorSet : public IntrusivePtrEnabled<DescriptorSet, DescriptorSetDeleter, MultiThreadCounter>
{
public:
    ~DescriptorSet() = default;

    bool                       IsValid() const { return m_set != VK_NULL_HANDLE; }
    VkDescriptorSet            GetSet() const { return m_set; }
    Device*                    GetDevice() const { return m_device; }
    const DescriptorSetLayout* GetLayout() const { return m_layout; }
    bool                       HasWrittenBinding(uint32_t binding) const;
    void                       MarkFrozen() const { m_frozen = true; }
    bool                       IsFrozen() const { return m_frozen; }

    [[nodiscard]] bool WriteCombinedImageSampler(uint32_t         binding,
                                                 const ImageView& view,
                                                 const Sampler&   sampler,
                                                 VkImageLayout    imageLayout,
                                                 uint32_t         arrayElement = 0);

    [[nodiscard]] bool WriteUniformBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement = 0);
    [[nodiscard]] bool WriteStorageBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement = 0);
    [[nodiscard]] bool WriteDynamicStorageBuffer(uint32_t      binding,
                                                 const Buffer& buffer,
                                                 VkDeviceSize  offset,
                                                 VkDeviceSize  range,
                                                 uint32_t      arrayElement = 0);
    [[nodiscard]] bool WriteSampledImage(uint32_t binding, const ImageView& view, VkImageLayout imageLayout, uint32_t arrayElement = 0);
    [[nodiscard]] bool WriteSampler(uint32_t binding, const Sampler& sampler, uint32_t arrayElement = 0);

private:
    friend class CommandBuffer;
    friend class DescriptorSetAllocator;
    friend struct DescriptorSetDeleter;

    bool ValidateDynamicOffsets(std::span<const uint32_t> offsets) const;
    struct DynamicBufferRange
    {
        VkDeviceSize offset, range, bufferSize;
    };

    struct BindingWriteState
    {
        std::vector<bool>               writtenElements;
        std::vector<DynamicBufferRange> dynamicRanges;
        uint32_t                        remaining = 0;
    };

    DescriptorSet(Device& device, const DescriptorSetLayout& layout, DescriptorSetAllocator& allocator);
    bool CanWrite(VkDescriptorType type, uint32_t binding, uint32_t arrayElement) const;
    bool WriteBuffer(VkDescriptorType type, uint32_t binding, const Buffer& buffer, VkDeviceSize offset, VkDeviceSize range, uint32_t arrayElement);
    bool WriteImage(VkDescriptorType type, uint32_t binding, uint32_t arrayElement, const ImageView* view, const Sampler* sampler, VkImageLayout imageLayout);
    void MarkWrittenElement(uint32_t binding, uint32_t arrayElement);
    void Release() noexcept;

    Device*                        m_device     = nullptr;
    VkDescriptorSet                m_set        = VK_NULL_HANDLE;
    const DescriptorSetLayout*     m_layout     = nullptr;
    DescriptorSetAllocator*        m_allocator  = nullptr;
    size_t                         m_blockIndex = 0;
    std::vector<BindingWriteState> m_bindingWrites;
    mutable bool                   m_frozen = false;
};

using DescriptorSetHandle = IntrusivePtr<DescriptorSet>;

}  // namespace spark::rhi
