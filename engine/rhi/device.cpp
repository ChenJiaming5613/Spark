#include "device.h"

namespace spark::rhi {

void Device::SetContext(const Context& context)
{
    m_context        = &context;
    m_instance       = context.GetInstance();
    m_physicalDevice = context.GetPhysicalDevice();
    m_device         = context.GetDevice();
    m_queueInfo      = context.GetQueueInfo();
}

Device::PerFrame::PerFrame(Device* device, uint8_t frameIndex)
    : device(*device)
    , frameIndex(frameIndex)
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

Device::PerFrame::~PerFrame() {}

}  // namespace spark::rhi