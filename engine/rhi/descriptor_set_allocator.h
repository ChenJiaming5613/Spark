#pragma once

#include <array>
#include <optional>
#include "descriptor_set.h"

namespace spark::rhi {

class DescriptorSetAllocator final
{
    struct PoolBudget
    {
        std::array<VkDescriptorPoolSize, 2> sizes{};
        uint32_t                            sizeCount = 0;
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

    struct PoolBlock
    {
        VkDescriptorPool pool     = VK_NULL_HANDLE;
        uint32_t         liveSets = 0;
    };

    void                             Free(size_t blockIndex, VkDescriptorSet set) noexcept;
    VkResult                         CreatePool(VkDescriptorPool& outPool) const;
    static std::optional<PoolBudget> ComputePoolBudget(std::span<const VkDescriptorSetLayoutBinding> bindings);

    static constexpr uint32_t  SetsPerPool = 16;
    Device&                    m_device;
    const DescriptorSetLayout& m_layout;
    PoolBudget                 m_budget;
    std::vector<PoolBlock>     m_blocks;
};

}  // namespace spark::rhi
