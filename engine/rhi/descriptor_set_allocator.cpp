#include "descriptor_set_allocator.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <utility>

#include "device.h"
#include "base/log.h"

namespace spark::rhi {

DescriptorSetAllocator::DescriptorSetAllocator(Device& device, const DescriptorSetLayout& layout, const PoolBudget& budget)
    : m_device(device)
    , m_layout(layout)
    , m_budget(budget)
{
}

std::optional<DescriptorSetAllocator::PoolBudget> DescriptorSetAllocator::ComputePoolBudget(std::span<const VkDescriptorSetLayoutBinding> bindings)
{
    std::array<uint64_t, PoolTypes.size()> totals{};
    for(const auto& binding : bindings)
    {
        const auto type = std::ranges::find(PoolTypes, binding.descriptorType);
        if(type == PoolTypes.end() || binding.descriptorCount == 0)
            return std::nullopt;
        totals[static_cast<size_t>(type - PoolTypes.begin())] += binding.descriptorCount;
    }

    PoolBudget budget;
    for(size_t i = 0; i < totals.size(); ++i)
    {
        if(totals[i] > std::numeric_limits<uint32_t>::max() / SetsPerPool)
            return std::nullopt;
        if(totals[i] != 0)
            budget.sizes[budget.sizeCount++] = {PoolTypes[i], static_cast<uint32_t>(totals[i] * SetsPerPool)};
    }
    return budget;
}

DescriptorSetAllocator::~DescriptorSetAllocator()
{
    for(size_t i = 0; i < m_descriptorPools.size(); ++i)
    {
        if(m_usedSetCounts[i] != 0)
        {
            SPARK_LOG_WARN("Destroying a descriptor pool for layout {} with {} outstanding allocations.",
                           static_cast<const void*>(&m_layout), m_usedSetCounts[i]);
        }
        vkDestroyDescriptorPool(m_device.GetDevice(), m_descriptorPools[i], nullptr);
    }
}

VkResult DescriptorSetAllocator::CreatePool(VkDescriptorPool& outPool) const
{
    const VkDescriptorPoolCreateInfo info{
        .sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .flags         = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
        .maxSets       = SetsPerPool,
        .poolSizeCount = m_budget.sizeCount,
        .pPoolSizes    = m_budget.sizes.data(),
    };
    VkDescriptorPool pool   = VK_NULL_HANDLE;
    const VkResult   result = vkCreateDescriptorPool(m_device.GetDevice(), &info, nullptr, &pool);
    outPool                 = result == VK_SUCCESS ? pool : VK_NULL_HANDLE;
    return result;
}

DescriptorSetHandle DescriptorSetAllocator::Allocate()
{
    auto                        wrapper = std::unique_ptr<DescriptorSet>(new DescriptorSet(m_device, m_layout, *this));
    const VkDevice              device  = m_device.GetDevice();
    const VkDescriptorSetLayout layout  = m_layout.GetLayout();
    VkDescriptorSet             set     = VK_NULL_HANDLE;
    const auto                  allocateSet = [&](VkDescriptorPool pool) {
        const VkDescriptorSetAllocateInfo info{
            .sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
            .descriptorPool     = pool,
            .descriptorSetCount = 1,
            .pSetLayouts        = &layout,
        };
        return vkAllocateDescriptorSets(device, &info, &set);
    };
    const auto publishSet = [&](size_t index) {
        wrapper->m_set        = set;
        wrapper->m_blockIndex = index;
        ++m_usedSetCounts[index];
        return DescriptorSetHandle(wrapper.release());
    };

    for(size_t poolIdx = 0; poolIdx < m_descriptorPools.size(); ++poolIdx)
    {
        if(m_usedSetCounts[poolIdx] == SetsPerPool)
            continue;

        const VkResult result = allocateSet(m_descriptorPools[poolIdx]);
        if(result == VK_SUCCESS)
            return publishSet(poolIdx);

        if(result == VK_ERROR_OUT_OF_POOL_MEMORY || result == VK_ERROR_FRAGMENTED_POOL)
        {
            SPARK_LOG_WARN("vkAllocateDescriptorSets returned ({}) for layout {}, pool {} with {}/{} occupied sets.",
                           static_cast<int>(result), static_cast<const void*>(&m_layout), poolIdx,
                           m_usedSetCounts[poolIdx], SetsPerPool);
            continue;
        }

        SPARK_LOG_ERROR("vkAllocateDescriptorSets failed ({}) for layout {}, pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), poolIdx);
        return {};
    }

    struct PendingPool
    {
        VkDevice         device;
        VkDescriptorPool pool = VK_NULL_HANDLE;

        ~PendingPool()
        {
            if(pool != VK_NULL_HANDLE)
                vkDestroyDescriptorPool(device, pool, nullptr);
        }
    } pending{device};

    const size_t index  = m_descriptorPools.size();
    VkResult     result = CreatePool(pending.pool);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateDescriptorPool failed ({}) for layout {}, pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), index);
        return {};
    }

    result = allocateSet(pending.pool);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkAllocateDescriptorSets failed ({}) for layout {}, new pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), index);
        return {};
    }

    m_descriptorPools.push_back(pending.pool);
    try
    {
        m_usedSetCounts.push_back(0);
    }
    catch(...)
    {
        m_descriptorPools.pop_back();
        throw;
    }

    // The allocator takes ownership once both pool records have been stored.
    pending.pool = VK_NULL_HANDLE;
    return publishSet(index);
}

void DescriptorSetAllocator::Free(size_t poolIndex, VkDescriptorSet descriptorSet) noexcept
{
    if(poolIndex >= m_descriptorPools.size() || m_usedSetCounts[poolIndex] == 0)
    {
        SPARK_LOG_ERROR("Invalid descriptor set release for layout {}, pool {}.", static_cast<const void*>(&m_layout), poolIndex);
        return;
    }

    const VkResult result = vkFreeDescriptorSets(m_device.GetDevice(), m_descriptorPools[poolIndex], 1, &descriptorSet);
    if(result == VK_SUCCESS)
    {
        --m_usedSetCounts[poolIndex];
    }
    else
    {
        SPARK_LOG_ERROR("vkFreeDescriptorSets failed ({}) for layout {}, pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), poolIndex);
    }
}

}  // namespace spark::rhi
