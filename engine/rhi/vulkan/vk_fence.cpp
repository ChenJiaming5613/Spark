#include "vk_fence.h"
#include "vk_device.h"

namespace spark::rhi::vk {

Fence::Fence(const DeviceHandle& device)
    : m_device(device)
{
}

uint64_t Fence::GetCompletedValue() const
{
    return static_cast<Device*>(m_device.get())->GetFenceValue();
}

void Fence::Wait(uint64_t value)
{
    m_device->WaitForFence(FenceHandle(), value);
}

}  // namespace spark::rhi::vk
