#include "fence.h"
#include "utils/log.h"

namespace spark::rhi {

Fence::Fence(VkDevice device)
    : m_device(device)
{
    const VkFenceCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if(vkCreateFence(m_device, &createInfo, nullptr, &m_fence) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateFence failed.");
    }
}

Fence::~Fence()
{
    if(m_device != VK_NULL_HANDLE && m_fence != VK_NULL_HANDLE)
    {
        vkDestroyFence(m_device, m_fence, nullptr);
    }
}

bool Fence::WaitFence(uint64_t timeout) const
{
    if(m_device == VK_NULL_HANDLE || m_fence == VK_NULL_HANDLE)
        return false;

    if(vkWaitForFences(m_device, 1, &m_fence, VK_TRUE, timeout) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkWaitForFences failed.");
        return false;
    }

    return true;
}

bool Fence::ResetFence() const
{
    if(m_device == VK_NULL_HANDLE || m_fence == VK_NULL_HANDLE)
        return false;

    if(vkResetFences(m_device, 1, &m_fence) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkResetFences failed.");
        return false;
    }

    return true;
}

}  // namespace spark::rhi
