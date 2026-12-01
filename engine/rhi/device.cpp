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
}

}  // namespace spark::rhi