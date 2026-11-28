#pragma once

#include "rhi.h"

#include <volk.h>

namespace spark::rhi::vk {

class Fence final : public IFence
{
public:
    Fence(const DeviceHandle& device, const FenceDesc& desc);
    ~Fence();

    uint64_t GetCompletedValue() const override;
    void     Wait(uint64_t value) override;

    VkSemaphore GetSemaphore() const { return m_semaphore; }

private:
    DeviceHandle m_device;
    VkSemaphore  m_semaphore = VK_NULL_HANDLE;
    VkFence      m_fence     = VK_NULL_HANDLE;
    bool         m_isCpu     = true;
};

}  // namespace spark::rhi::vk
