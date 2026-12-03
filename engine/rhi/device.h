#pragma once

#include <memory>
#include <vector>
#include <volk.h>
#include "utils/intrusive.h"
#include "context.h"
#include "command_pool.h"
#include "command_buffer.h"
#include "semaphore.h"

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

    void InitFrameContexts(uint32_t frameContextCount);

    void NextFrameContext();

    SemaphoreHandle RequestSemaphore(VkSemaphoreTypeKHR semaphoreType);

    void SetAcquireSemaphore(uint32_t swapchainImageIndex, Semaphore acquireSemaphore);

    CommandBufferHandle RequestCommandBuffer(CommandBufferType commandBufferType = CommandBufferType::Generic);

    void Submit(CommandBufferHandle& cmd);

private:
    struct FrameContext
    {
        FrameContext(Device* device, uint32_t frameContextIndex);
        ~FrameContext();
        FrameContext(const FrameContext&)            = delete;
        FrameContext& operator=(const FrameContext&) = delete;

        void Begin();

        Device&  device;
        uint32_t frameContextIndex;

        std::array<std::vector<CommandPool>, QueueTypeCount> commandPools;
        std::array<VkFence, QueueTypeCount>                  fences;
    };

    FrameContext& GetFrameContext() const;

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    const Context*   m_context        = nullptr;
    QueueInfo        m_queueInfo;

    uint32_t                                   m_threadCount = 1;
    std::vector<std::unique_ptr<FrameContext>> m_frameContexts;
    uint32_t                                   m_frameContextIndex = 0;
};

using DeviceHandle = IntrusivePtr<Device>;

}  // namespace spark::rhi