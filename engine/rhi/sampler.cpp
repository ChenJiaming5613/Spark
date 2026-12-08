#include "sampler.h"
#include "device.h"

namespace spark::rhi {

Sampler::Sampler(Device& device, VkSampler sampler)
    : m_device(&device)
    , m_sampler(sampler)
{
}

Sampler::~Sampler()
{
    if(m_device != nullptr && m_sampler != VK_NULL_HANDLE)
    {
        vkDestroySampler(m_device->GetDevice(), m_sampler, nullptr);
    }
}

}  // namespace spark::rhi
