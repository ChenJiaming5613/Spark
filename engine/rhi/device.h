#pragma once

#include <cstdint>
#include <vector>
#include <volk.h>
#include "utils/intrusive.h"
#include "context.h"
#include "command_pool.h"

namespace spark::rhi {

class Device : public IntrusivePtrEnabled<Device, std::default_delete<Device>, MultiThreadCounter>
{
public:
    Device() = default;

    Device(Device&&)            = delete;
    Device& operator=(Device&&) = delete;

    ~Device() = default;

    void SetContext(const Context& context);

    VkDevice GetDevice() const { return m_device; }

    const QueueInfo& GetQueueInfo() const { return m_queueInfo; }

private:
    struct PerFrame
    {
        PerFrame(Device* device, uint8_t frameIndex);
        ~PerFrame();
        PerFrame(const PerFrame&)            = delete;
        PerFrame& operator=(const PerFrame&) = delete;

        Device& device;
        uint8_t frameIndex;

        std::vector<CommandPool> commandPools[static_cast<uint8_t>(QueueType::Count)];
        VkFence                  fences[static_cast<uint8_t>(QueueType::Count)];
    };


    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    const Context*   m_context        = nullptr;
    QueueInfo        m_queueInfo;

    uint32_t m_threadCount = 1;
};

using DeviceHandle = IntrusivePtr<Device>;

}  // namespace spark::rhi