#pragma once

#include "rhi.h"

#include <volk.h>

namespace spark::rhi::vk {

class Texture final : public RefCounter<ITexture>
{
public:
    Texture(const TextureDesc& desc, VkImage image, TextureLayout initialLayout);

    const TextureDesc& GetDesc() const override { return m_desc; }
    VkImage            GetImage() const { return m_image; }
    TextureLayout      GetLayout() const override { return m_layout; }

    void* GetNativeImage() const override;

    void SetLayout(TextureLayout layout) { m_layout = layout; }

private:
    TextureDesc   m_desc;
    VkImage       m_image;
    TextureLayout m_layout;
};

}  // namespace spark::rhi::vk
