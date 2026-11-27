#pragma once

#include <volk.h>
#include "utils/intrusive.h"

namespace spark::rhi {

class Semaphore;
struct SemaphoreDeleter
{
    void operator()(Semaphore* semaphore);
};

class Semaphore : public IntrusivePtrEnabled<Semaphore, SemaphoreDeleter, MultiThreadCounter>
{
public:
    friend struct SemaphoreDeleter;

    explicit Semaphore(VkDevice device, VkSemaphoreTypeKHR semaphoreType);
    Semaphore(const Semaphore&)            = delete;
    Semaphore& operator=(const Semaphore&) = delete;

    bool               IsValid() const { return m_semaphore != VK_NULL_HANDLE; }
    const VkSemaphore& GetSemaphore() const { return m_semaphore; }

    ~Semaphore();

private:
    VkDevice           m_device        = VK_NULL_HANDLE;
    VkSemaphore        m_semaphore     = VK_NULL_HANDLE;
    VkSemaphoreTypeKHR m_semaphoreType = VK_SEMAPHORE_TYPE_BINARY_KHR;
};

using SemaphoreHandle = IntrusivePtr<Semaphore>;

}  // namespace spark::rhi