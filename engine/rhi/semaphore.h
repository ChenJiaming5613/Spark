#pragma once

#include <volk.h>
#include "utils/intrusive.h"

namespace spark::rhi {

class Device;
class Semaphore;
struct SemaphoreDeleter
{
    void operator()(Semaphore* semaphore);
};

class Semaphore : public IntrusivePtrEnabled<Semaphore, SemaphoreDeleter, MultiThreadCounter>
{
public:
    friend struct SemaphoreDeleter;

    const VkSemaphore& GetSemaphore() const { return m_semaphore; }

    ~Semaphore();

private:
    friend class Device;
    Device*            m_device;
    VkSemaphore        m_semaphore     = VK_NULL_HANDLE;
    VkSemaphoreTypeKHR m_semaphoreType = VK_SEMAPHORE_TYPE_BINARY_KHR;
};

using SemaphoreHandle = IntrusivePtr<Semaphore>;

}  // namespace spark::rhi