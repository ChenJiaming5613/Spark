#pragma once

#include <volk.h>
#include "utils/intrusive.h"
#include "context.h"

namespace spark::rhi {

class Device : public IntrusivePtrEnabled<Device, std::default_delete<Device>, MultiThreadCounter>
{
public:
    Device() = default;

    Device(Device&&)            = delete;
    Device& operator=(Device&&) = delete;

    ~Device() = default;

    void SetContext(const Context& context);

private:
    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    const Context*   m_context        = nullptr;
    QueueInfo        m_queueInfo;
};

using DeviceHandle = IntrusivePtr<Device>;

}  // namespace spark::rhi