#include "vk_texture.h"

namespace spark::rhi::vk {

Texture::Texture(const TextureDesc& desc, VkImage image, TextureLayout initialLayout)
    : m_desc(desc)
    , m_image(image)
    , m_layout(initialLayout)
{
}

void* Texture::GetNativeImage() const
{
    return reinterpret_cast<void*>(m_image);
}

}  // namespace spark::rhi::vk
