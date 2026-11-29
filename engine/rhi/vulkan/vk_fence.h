#pragma once

#include "rhi.h"

#include <volk.h>

namespace spark::rhi::vk {

class Fence final : public RefCounter<IFence>
{
public:
    Fence(IDevice& device, const FenceDesc& desc);
    ~Fence();

    uint64_t GetCompletedValue() const override;
    void     Wait(uint64_t value) override;

    VkFence GetFence() const { return m_fence; }

private:
    IDevice& m_device;
    VkFence  m_fence = VK_NULL_HANDLE;
};

}  // namespace spark::rhi::vk
