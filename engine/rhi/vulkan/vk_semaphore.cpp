#include "vk_semaphore.h"
#include "vk_common.h"
#include "vk_device.h"

#include <utils/log.h>

#include <utility>

namespace spark::rhi::vk {

Semaphore::Semaphore(IDevice& device, const SemaphoreDesc& desc)
    : m_device(device)
{
    if(desc.type != SemaphoreType::Binary)
    {
        SPARK_LOG_ERROR("[VulkanSemaphore] only binary semaphores are supported");
        return;
    }

    const VkDevice              vkDevice = static_cast<Device&>(m_device).GetDevice();
    const VkSemaphoreCreateInfo info     = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    VK_CHECK(vkCreateSemaphore(vkDevice, &info, nullptr, &m_semaphore));
}

Semaphore::~Semaphore()
{
    if(m_semaphore != VK_NULL_HANDLE)
    {
        vkDestroySemaphore(static_cast<Device&>(m_device).GetDevice(), m_semaphore, nullptr);
    }
}

}  // namespace spark::rhi::vk
