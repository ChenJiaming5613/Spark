#include "vk_semaphore.h"
#include "vk_common.h"
#include "vk_device.h"

#include <utils/log.h>

namespace spark::rhi::vk {

Semaphore::Semaphore(const DeviceHandle& device, const SemaphoreDesc& desc)
    : m_device(device)
{
    if(desc.type != SemaphoreType::Binary)
    {
        SPARK_LOG_ERROR("[VulkanSemaphore] only binary semaphores are supported");
        return;
    }

    const VkDevice              vkDevice = static_cast<Device*>(m_device.get())->GetDevice();
    const VkSemaphoreCreateInfo info     = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    VK_CHECK(vkCreateSemaphore(vkDevice, &info, nullptr, &m_semaphore));
}

Semaphore::~Semaphore()
{
    if(m_semaphore != VK_NULL_HANDLE)
    {
        const VkDevice vkDevice = static_cast<Device*>(m_device.get())->GetDevice();
        vkDestroySemaphore(vkDevice, m_semaphore, nullptr);
    }
}

}  // namespace spark::rhi::vk
