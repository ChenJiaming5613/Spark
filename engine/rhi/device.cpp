#include "device.h"

#include "utils/log.h"

namespace spark::rhi {

void Device::SetContext(const Context& context)
{
    m_context        = &context;
    m_instance       = context.GetInstance();
    m_physicalDevice = context.GetPhysicalDevice();
    m_device         = context.GetDevice();
    m_queueInfo      = context.GetQueueInfo();

    InitFrameContexts(2);
}

void Device::InitFrameContexts(uint32_t frameContextCount)
{
    m_frameContexts.clear();
    for(uint32_t frameContextIndex = 0; frameContextIndex < frameContextCount; ++frameContextIndex)
    {
        m_frameContexts.emplace_back(std::make_unique<FrameContext>(this, frameContextIndex));
    }
}

void Device::NextFrameContext()
{
    m_frameContextIndex++;
    if(m_frameContextIndex >= m_frameContexts.size())
    {
        m_frameContextIndex = 0;
    }

    GetFrameContext().Begin();
}

SemaphoreHandle Device::RequestSemaphore(VkSemaphoreTypeKHR semaphoreType)
{
    return SemaphoreHandle();
}

void Device::SetAcquireSemaphore(uint32_t swapchainImageIndex, Semaphore acquireSemaphore) {}

CommandBufferHandle Device::RequestCommandBuffer(CommandBufferType commandBufferType)
{
    return CommandBufferHandle();
}

void Device::Submit(CommandBufferHandle& cmd) {}

Device::FrameContext::FrameContext(Device* device, uint32_t frameContextIndex)
    : device(*device)
    , frameContextIndex(frameContextIndex)
{
    for(uint8_t i = 0; i < static_cast<uint8_t>(QueueType::Count); ++i)
    {
        commandPools[i].reserve(device->m_threadCount);
        for(uint32_t j = 0; j < device->m_threadCount; ++j)
        {
            commandPools[i].emplace_back(device, device->GetQueueInfo().queueFamilyIndices[i]);
        }
    }
}

Device::FrameContext::~FrameContext() {}

void Device::FrameContext::Begin() {}

Device::FrameContext& Device::GetFrameContext() const
{
    SPARK_ASSERT(m_frameContextIndex < m_frameContexts.size());
    SPARK_ASSERT(m_frameContexts[m_frameContextIndex]);
    return *m_frameContexts[m_frameContextIndex];
}

}  // namespace spark::rhi