#include "command_pool.h"
#include "device.h"
#include "utils/log.h"
#include "vulkan/vulkan_core.h"

namespace spark::rhi {

CommandPool::CommandPool(Device* device, uint32_t queueFamilyIndex)
    : m_device(device)
{
    VkCommandPoolCreateInfo createInfo{
        .sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags            = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
        .queueFamilyIndex = queueFamilyIndex,
    };

    if(queueFamilyIndex != VK_QUEUE_FAMILY_IGNORED)
    {
        vkCreateCommandPool(m_device->GetDevice(), &createInfo, nullptr, &m_commandPool);
    }
};

CommandPool::~CommandPool()
{
    if(!m_commandBuffers.empty())
    {
        vkFreeCommandBuffers(m_device->GetDevice(), m_commandPool, static_cast<uint32_t>(m_commandBuffers.size()),
                             m_commandBuffers.data());
    }

    if(m_commandPool != VK_NULL_HANDLE)
    {
        vkDestroyCommandPool(m_device->GetDevice(), m_commandPool, nullptr);
    }
}

CommandPool::CommandPool(CommandPool&& other) noexcept
{
    *this = std::move(other);
}

CommandPool& CommandPool::operator=(CommandPool&& other) noexcept
{
    if(this != &other)
    {
        m_device = other.m_device;
        if(!m_commandBuffers.empty())
        {
            vkFreeCommandBuffers(m_device->GetDevice(), m_commandPool, static_cast<uint32_t>(m_commandBuffers.size()),
                                 m_commandBuffers.data());
        }
        if(m_commandPool != VK_NULL_HANDLE)
            vkDestroyCommandPool(m_device->GetDevice(), m_commandPool, nullptr);

        m_commandPool = VK_NULL_HANDLE;
        m_commandBuffers.clear();
        std::swap(m_commandPool, other.m_commandPool);
        std::swap(m_commandBuffers, other.m_commandBuffers);
        m_commandBufferIndex       = other.m_commandBufferIndex;
        other.m_commandBufferIndex = 0;
    }
    return *this;
}

VkCommandBuffer CommandPool::RequestCommandBuffer()
{
    SPARK_ASSERT(m_commandPool != VK_NULL_HANDLE);
    if(m_commandBufferIndex < m_commandBuffers.size())
    {
        return m_commandBuffers[m_commandBufferIndex++];
    }

    VkCommandBuffer             commandBuffer = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo allocInfo{
        .sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool        = m_commandPool,
        .level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };

    vkAllocateCommandBuffers(m_device->GetDevice(), &allocInfo, &commandBuffer);
    m_commandBuffers.push_back(commandBuffer);
    m_commandBufferIndex++;
    return commandBuffer;
}

void CommandPool::Reset()
{
    if(m_commandPool == VK_NULL_HANDLE)
        return;

    if(m_commandBufferIndex > 0)
    {
        vkResetCommandPool(m_device->GetDevice(), m_commandPool, 0);
    }

    m_commandBufferIndex = 0;
}

void CommandPool::Clear()
{
    if(m_commandPool == VK_NULL_HANDLE)
        return;

    vkResetCommandPool(m_device->GetDevice(), m_commandPool, VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT);
    if(!m_commandBuffers.empty())
    {
        vkFreeCommandBuffers(m_device->GetDevice(), m_commandPool, static_cast<uint32_t>(m_commandBuffers.size()),
                             m_commandBuffers.data());
    }

    m_commandBuffers.clear();
    m_commandBufferIndex = 0;
    vkTrimCommandPool(m_device->GetDevice(), m_commandPool, 0);
}

}  // namespace spark::rhi