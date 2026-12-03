#include "semaphore.h"
#include "device.h"

namespace spark::rhi {

void SemaphoreDeleter::operator()(Semaphore* semaphore)
{
    delete semaphore;
}

Semaphore::~Semaphore()
{
    if(m_semaphore)
        vkDestroySemaphore(m_device->GetDevice(), m_semaphore, nullptr);
}

}  // namespace spark::rhi