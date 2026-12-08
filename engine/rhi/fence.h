#pragma once

#include <volk.h>
#include "utils/intrusive.h"

namespace spark::rhi {

class Device;

class Fence : public IntrusivePtrEnabled<Fence, std::default_delete<Fence>, MultiThreadCounter>
{
public:
    ~Fence();

    bool           IsValid() const { return m_fence != VK_NULL_HANDLE; }
    const VkFence& GetFence() const { return m_fence; }

    bool WaitFence(uint64_t timeout = UINT64_MAX) const;
    bool ResetFence() const;

private:
    friend class Device;

    Fence(Device& device, VkFence fence);

    Device* m_device = nullptr;
    VkFence m_fence  = VK_NULL_HANDLE;
};

using FenceHandle = IntrusivePtr<Fence>;

}  // namespace spark::rhi
