#pragma once

#include <volk.h>
#include "base/intrusive.h"

namespace spark::rhi {

struct SemaphoreCreateInfo
{
    VkSemaphoreTypeKHR semaphoreType = VK_SEMAPHORE_TYPE_BINARY_KHR;
};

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

    Semaphore(const Semaphore&)            = delete;
    Semaphore& operator=(const Semaphore&) = delete;

    bool               IsValid() const { return m_semaphore != VK_NULL_HANDLE; }
    const VkSemaphore& GetSemaphore() const { return m_semaphore; }

    ~Semaphore();

private:
    friend class Device;

    Semaphore(Device& device, VkSemaphore semaphore, const SemaphoreCreateInfo& semaphoreCreateInfo);

    Device*            m_device        = nullptr;
    VkSemaphore        m_semaphore     = VK_NULL_HANDLE;
    VkSemaphoreTypeKHR m_semaphoreType = VK_SEMAPHORE_TYPE_BINARY_KHR;
};

using SemaphoreHandle = IntrusivePtr<Semaphore>;

}  // namespace spark::rhi