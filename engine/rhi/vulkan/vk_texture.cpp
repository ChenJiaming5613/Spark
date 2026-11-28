#include "vk_texture.h"
#include "vk_device.h"

namespace spark::rhi::vk {

Texture::Texture(const DeviceHandle& device, const TextureDesc& desc, VkImage image, TextureLayout initialLayout)
    : m_device(device)
    , m_desc(desc)
    , m_image(image)
    , m_layout(initialLayout)
{
}

}  // namespace spark::rhi::vk
