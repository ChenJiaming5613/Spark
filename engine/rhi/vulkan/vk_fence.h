#pragma once
#include "rhi.h"

namespace spark::rhi::vk {

class Device;

class Fence final : public IFence
{
public:
    explicit Fence(const DeviceHandle& device);

    uint64_t GetCompletedValue() const override;
    void     Wait(uint64_t value) override;

private:
    DeviceHandle m_device;
};

}  // namespace spark::rhi::vk
