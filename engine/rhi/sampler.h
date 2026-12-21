#pragma once

#include <volk.h>

namespace spark::rhi {

class Device;

struct SamplerCreateInfo
{
    VkFilter             minFilter    = VK_FILTER_NEAREST;
    VkFilter             magFilter    = VK_FILTER_NEAREST;
    VkSamplerMipmapMode  mipmapMode   = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    VkSamplerAddressMode addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    float                mipLodBias   = 0.0F;
    float                minLod       = 0.0F;
    float                maxLod       = 0.0F;

    bool operator==(const SamplerCreateInfo&) const = default;
};

class Sampler
{
public:
    Sampler(const Sampler&)            = delete;
    Sampler& operator=(const Sampler&) = delete;
    Sampler(Sampler&&)                 = delete;
    Sampler& operator=(Sampler&&)      = delete;
    ~Sampler();

    bool                     IsValid() const { return m_sampler != VK_NULL_HANDLE; }
    VkSampler                GetSampler() const { return m_sampler; }
    Device*                  GetDevice() const { return m_device; }
    const SamplerCreateInfo& GetCreateInfo() const { return m_createInfo; }
    bool                     Matches(const SamplerCreateInfo& createInfo) const;

private:
    friend class Device;

    Sampler(Device& device, VkSampler sampler, const SamplerCreateInfo& createInfo);

    Device*           m_device  = nullptr;
    VkSampler         m_sampler = VK_NULL_HANDLE;
    SamplerCreateInfo m_createInfo;
};

}  // namespace spark::rhi
