#pragma once

#include <memory>
#include <volk.h>
#include "base/intrusive.h"

namespace spark::rhi {

class Device;

struct SamplerCreateInfo
{
    VkFilter             minFilter    = VK_FILTER_NEAREST;
    VkFilter             magFilter    = VK_FILTER_NEAREST;
    VkSamplerAddressMode addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
};

class Sampler : public IntrusivePtrEnabled<Sampler, std::default_delete<Sampler>, MultiThreadCounter>
{
public:
    ~Sampler();

    bool      IsValid() const { return m_sampler != VK_NULL_HANDLE; }
    VkSampler GetSampler() const { return m_sampler; }
    Device*   GetDevice() const { return m_device; }

private:
    friend class Device;

    Sampler(Device& device, VkSampler sampler);

    Device*   m_device  = nullptr;
    VkSampler m_sampler = VK_NULL_HANDLE;
};

using SamplerHandle = IntrusivePtr<Sampler>;

}  // namespace spark::rhi
