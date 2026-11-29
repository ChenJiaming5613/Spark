#include "vk_fence.h"
#include "vk_common.h"
#include "vk_device.h"

namespace spark::rhi::vk {

Fence::Fence(const DeviceHandle& device, const FenceDesc& desc)
    : m_device(device)
{
    (void)desc;

    const VkDevice vkDevice = static_cast<Device*>(m_device.get())->GetDevice();
    const VkFenceCreateInfo info = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT};
    VK_CHECK(vkCreateFence(vkDevice, &info, nullptr, &m_fence));
}

Fence::~Fence()
{
    if(m_fence != VK_NULL_HANDLE)
    {
        const VkDevice vkDevice = static_cast<Device*>(m_device.get())->GetDevice();
        vkDestroyFence(vkDevice, m_fence, nullptr);
    }
}

uint64_t Fence::GetCompletedValue() const
{
    if(m_fence == VK_NULL_HANDLE)
    {
        return 0;
    }
    return vkGetFenceStatus(static_cast<Device*>(m_device.get())->GetDevice(), m_fence) == VK_SUCCESS ? 1 : 0;
}

void Fence::Wait(uint64_t value)
{
    if(m_fence == VK_NULL_HANDLE || value == 0)
    {
        return;
    }
    VK_CHECK(vkWaitForFences(static_cast<Device*>(m_device.get())->GetDevice(), 1, &m_fence, VK_TRUE, UINT64_MAX));
}

}  // namespace spark::rhi::vk
