#include "descriptor_set_allocator.h"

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
    uint64_t uniformBuffers = 0;
    uint64_t imageSamplers  = 0;
    for(const auto& binding : bindings)
    {
        if(binding.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
            uniformBuffers += binding.descriptorCount;
        else
            imageSamplers += binding.descriptorCount;
    }

    uniformBuffers *= SetsPerPool;
    imageSamplers *= SetsPerPool;
    if(uniformBuffers > std::numeric_limits<uint32_t>::max() || imageSamplers > std::numeric_limits<uint32_t>::max())
        return std::nullopt;

    PoolBudget budget;
    if(uniformBuffers != 0)
        budget.sizes[budget.sizeCount++] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, static_cast<uint32_t>(uniformBuffers)};
    if(imageSamplers != 0)
        budget.sizes[budget.sizeCount++] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, static_cast<uint32_t>(imageSamplers)};
    return budget;
}

DescriptorSetAllocator::~DescriptorSetAllocator()
{
    for(const PoolBlock& block : m_blocks)
    {
        if(block.liveSets != 0)
            SPARK_LOG_WARN("Destroying a descriptor pool for layout {} with {} outstanding allocations.",
                           static_cast<const void*>(&m_layout), block.liveSets);
        vkDestroyDescriptorPool(m_device.GetDevice(), block.pool, nullptr);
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
        ++m_blocks[index].liveSets;
        return DescriptorSetHandle(wrapper.release());
    };

    for(size_t index = 0; index < m_blocks.size(); ++index)
    {
        const PoolBlock& block = m_blocks[index];
        if(block.liveSets == SetsPerPool)
            continue;

        const VkResult result = allocateSet(block.pool);
        if(result == VK_SUCCESS)
            return publishSet(index);

        if(result == VK_ERROR_OUT_OF_POOL_MEMORY || result == VK_ERROR_FRAGMENTED_POOL)
        {
            SPARK_LOG_WARN("vkAllocateDescriptorSets returned ({}) for layout {}, pool {} with {}/{} occupied sets.",
                           static_cast<int>(result), static_cast<const void*>(&m_layout), index, block.liveSets, SetsPerPool);
            continue;
        }

        SPARK_LOG_ERROR("vkAllocateDescriptorSets failed ({}) for layout {}, pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), index);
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

    // Prepare the vector slot before acquiring any Vulkan handles.
    const size_t index = m_blocks.size();
    m_blocks.emplace_back();
    VkResult result = CreatePool(pending.pool);
    if(result != VK_SUCCESS)
    {
        m_blocks.pop_back();
        SPARK_LOG_ERROR("vkCreateDescriptorPool failed ({}) for layout {}, pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), index);
        return {};
    }

    result = allocateSet(pending.pool);
    if(result != VK_SUCCESS)
    {
        m_blocks.pop_back();
        SPARK_LOG_ERROR("vkAllocateDescriptorSets failed ({}) for layout {}, new pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), index);
        return {};
    }

    m_blocks[index].pool = std::exchange(pending.pool, VK_NULL_HANDLE);
    return publishSet(index);
}

void DescriptorSetAllocator::Free(size_t blockIndex, VkDescriptorSet set) noexcept
{
    if(blockIndex >= m_blocks.size() || m_blocks[blockIndex].liveSets == 0)
    {
        SPARK_LOG_ERROR("Invalid descriptor set release for layout {}, pool {}.", static_cast<const void*>(&m_layout), blockIndex);
        return;
    }

    PoolBlock&     block  = m_blocks[blockIndex];
    const VkResult result = vkFreeDescriptorSets(m_device.GetDevice(), block.pool, 1, &set);
    if(result == VK_SUCCESS)
        --block.liveSets;
    else
        SPARK_LOG_ERROR("vkFreeDescriptorSets failed ({}) for layout {}, pool {}.", static_cast<int>(result),
                        static_cast<const void*>(&m_layout), blockIndex);
}

}  // namespace spark::rhi
