#pragma once

#include <array>
#include <optional>
#include "descriptor_set.h"

namespace spark::rhi {

class DescriptorSetAllocator final
{
    static constexpr std::array PoolTypes{
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC,
        VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,          VK_DESCRIPTOR_TYPE_SAMPLER,
    };

    struct PoolBudget
    {
        std::array<VkDescriptorPoolSize, PoolTypes.size()> sizes{};
        uint32_t                                           sizeCount = 0;
    };

public:
    DescriptorSetAllocator(Device& device, const DescriptorSetLayout& layout, const PoolBudget& budget);
    ~DescriptorSetAllocator();

    DescriptorSetAllocator(const DescriptorSetAllocator&)            = delete;
    DescriptorSetAllocator& operator=(const DescriptorSetAllocator&) = delete;

    DescriptorSetHandle Allocate();

private:
    friend class DescriptorSet;
    friend class Device;

    void                             Free(size_t poolIndex, VkDescriptorSet descriptorSet) noexcept;
    VkResult                         CreatePool(VkDescriptorPool& outPool) const;
    static std::optional<PoolBudget> ComputePoolBudget(std::span<const VkDescriptorSetLayoutBinding> bindings);

    static constexpr uint32_t     SetsPerPool = 16;
    Device&                       m_device;
    const DescriptorSetLayout&    m_layout;
    PoolBudget                    m_budget;
    std::vector<VkDescriptorPool> m_descriptorPools;
    std::vector<uint32_t>         m_usedSetCounts;
};

}  // namespace spark::rhi
