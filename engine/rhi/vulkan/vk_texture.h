#pragma once
#include "rhi.h"
#include <volk.h>

namespace spark::rhi::vk {

class Device;

class Texture final : public ITexture
{
public:
    Texture(const DeviceHandle& device, const TextureDesc& desc, VkImage image, TextureLayout initialLayout);

    const TextureDesc& GetDesc() const override { return m_desc; }
    void*              GetNativeImage() const override { return reinterpret_cast<void*>(m_image); }
    TextureLayout      GetLayout() const override { return m_layout; }

    void SetLayout(TextureLayout layout) { m_layout = layout; }

private:
    DeviceHandle  m_device;
    TextureDesc   m_desc;
    VkImage       m_image;
    TextureLayout m_layout;
};

}  // namespace spark::rhi::vk
