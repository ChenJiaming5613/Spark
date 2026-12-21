#include "sampler.h"
#include "device.h"

namespace spark::rhi {

Sampler::Sampler(Device& device, VkSampler sampler, const SamplerCreateInfo& createInfo)
    : m_device(&device)
    , m_sampler(sampler)
    , m_createInfo(createInfo)
{
}

Sampler::~Sampler()
{
    if(m_device != nullptr && m_sampler != VK_NULL_HANDLE)
    {
        vkDestroySampler(m_device->GetDevice(), m_sampler, nullptr);
    }
}

bool Sampler::Matches(const SamplerCreateInfo& createInfo) const
{
    return m_createInfo == createInfo;
}

}  // namespace spark::rhi
