#include "semaphore.h"
#include "device.h"

namespace spark::rhi {

void SemaphoreDeleter::operator()(Semaphore* semaphore)
{
    delete semaphore;
}

Semaphore::Semaphore(Device& device, VkSemaphore semaphore, const SemaphoreCreateInfo& semaphoreCreateInfo)
    : m_device(&device)
    , m_semaphore(semaphore)
    , m_semaphoreType(semaphoreCreateInfo.semaphoreType)
{
}

Semaphore::~Semaphore()
{
    if(m_device != nullptr && m_semaphore != VK_NULL_HANDLE)
    {
        vkDestroySemaphore(m_device->GetDevice(), m_semaphore, nullptr);
    }
}

}  // namespace spark::rhi