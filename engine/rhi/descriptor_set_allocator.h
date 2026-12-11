#pragma once

#include "descriptor_set.h"

namespace spark::rhi {

class DescriptorSetAllocator final
{
public:
    DescriptorSetAllocator(Device& device, const DescriptorSetLayout& layout);
    ~DescriptorSetAllocator();

    DescriptorSetAllocator(const DescriptorSetAllocator&)            = delete;
    DescriptorSetAllocator& operator=(const DescriptorSetAllocator&) = delete;

    DescriptorSetHandle Allocate();

private:
    friend class DescriptorSet;

    struct PoolBlock
    {
        VkDescriptorPool pool     = VK_NULL_HANDLE;
        uint32_t         liveSets = 0;
    };

    void     Free(size_t blockIndex, VkDescriptorSet set) noexcept;
    VkResult CreatePool(VkDescriptorPool& outPool) const;

    static constexpr uint32_t         SetsPerPool = 16;
    Device&                           m_device;
    const DescriptorSetLayout&        m_layout;
    std::vector<VkDescriptorPoolSize> m_poolSizes;
    std::vector<PoolBlock>            m_blocks;
};

}  // namespace spark::rhi
