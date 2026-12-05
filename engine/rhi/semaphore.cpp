#include "semaphore.h"
#include "utils/log.h"

namespace spark::rhi {

void SemaphoreDeleter::operator()(Semaphore* semaphore)
{
    delete semaphore;
}

Semaphore::Semaphore(VkDevice device, VkSemaphoreTypeKHR semaphoreType)
    : m_device(device)
    , m_semaphoreType(semaphoreType)
{
    VkSemaphoreCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    if(vkCreateSemaphore(m_device, &createInfo, nullptr, &m_semaphore) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateSemaphore failed.");
    }
}

Semaphore::~Semaphore()
{
    if(m_device != VK_NULL_HANDLE && m_semaphore != VK_NULL_HANDLE)
    {
        vkDestroySemaphore(m_device, m_semaphore, nullptr);
    }
}

}  // namespace spark::rhi