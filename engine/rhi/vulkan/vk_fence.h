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

    VkFence GetFence() const { return m_fence; }

private:
    DeviceHandle m_device;
    VkFence      m_fence = VK_NULL_HANDLE;
};

}  // namespace spark::rhi::vk
