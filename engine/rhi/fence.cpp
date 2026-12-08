#include "fence.h"
#include "device.h"
#include "utils/log.h"

namespace spark::rhi {

Fence::Fence(Device& device, VkFence fence)
    : m_device(&device)
    , m_fence(fence)
{
}

Fence::~Fence()
{
    if(m_device != nullptr && m_fence != VK_NULL_HANDLE)
    {
        vkDestroyFence(m_device->GetDevice(), m_fence, nullptr);
    }
}

bool Fence::WaitFence(uint64_t timeout) const
{
    if(m_device == nullptr || m_fence == VK_NULL_HANDLE)
        return false;

    if(vkWaitForFences(m_device->GetDevice(), 1, &m_fence, VK_TRUE, timeout) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkWaitForFences failed.");
        return false;
    }

    return true;
}

bool Fence::ResetFence() const
{
    if(m_device == nullptr || m_fence == VK_NULL_HANDLE)
        return false;

    if(vkResetFences(m_device->GetDevice(), 1, &m_fence) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkResetFences failed.");
        return false;
    }

    return true;
}

}  // namespace spark::rhi
