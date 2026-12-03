#pragma once

#include <volk.h>
#include "utils/intrusive.h"

namespace spark::rhi {

class Device;
class Image;

class ImageView : public IntrusivePtrEnabled<ImageView, std::default_delete<ImageView>, MultiThreadCounter>
{
public:
    ~ImageView();

    VkImageView  GetView() const { return m_view; }
    const Image& GetImage() const { return *m_image; }

private:
    friend class Device;
    Device*      m_device = nullptr;
    const Image* m_image  = nullptr;
    VkImageView  m_view   = VK_NULL_HANDLE;
};

using ImageViewHandle = IntrusivePtr<ImageView>;

// Wraps a swapchain-owned VkImage and owns its default view.
class Image : public IntrusivePtrEnabled<Image, std::default_delete<Image>, MultiThreadCounter>
{
public:
    VkImage          GetImage() const { return m_image; }
    VkFormat         GetFormat() const { return m_format; }
    VkExtent2D       GetExtent() const { return m_extent; }
    const ImageView& GetView() const { return *m_view; }

private:
    friend class Device;
    VkImage                       m_image  = VK_NULL_HANDLE;
    VkFormat                      m_format = VK_FORMAT_UNDEFINED;
    VkExtent2D                    m_extent{};
    VkSurfaceTransformFlagBitsKHR m_transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkImageUsageFlags             m_usage     = 0;
    ImageViewHandle               m_view;
};

using ImageHandle = IntrusivePtr<Image>;

}  // namespace spark::rhi
