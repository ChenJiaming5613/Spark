#pragma once

#include "rhi.h"

#include <volk.h>

namespace spark::rhi::vk {

class Semaphore final : public ISemaphore
{
public:
    Semaphore(const DeviceHandle& device, const SemaphoreDesc& desc);
    ~Semaphore();

    VkSemaphore GetSemaphore() const { return m_semaphore; }

private:
    DeviceHandle m_device;
    VkSemaphore  m_semaphore = VK_NULL_HANDLE;
};

}  // namespace spark::rhi::vk
