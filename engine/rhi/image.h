#pragma once

#include <volk.h>
#include "utils/intrusive.h"

namespace spark::rhi {

class Image;

struct ImageInfo
{
    VkFormat                      format    = VK_FORMAT_UNDEFINED;
    VkExtent2D                    extent    = {};
    VkSurfaceTransformFlagBitsKHR transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkImageUsageFlags             usage     = 0;
};

class ImageView : public IntrusivePtrEnabled<ImageView, std::default_delete<ImageView>, MultiThreadCounter>
{
public:
    ImageView(VkDevice device, VkImage image, VkFormat format, Image* imageOwner);
    ~ImageView();

    bool         IsValid() const { return m_view != VK_NULL_HANDLE; }
    VkImageView  GetView() const { return m_view; }
    const Image& GetImage() const { return *m_image; }

private:
    VkDevice     m_device = VK_NULL_HANDLE;
    const Image* m_image  = nullptr;
    VkImageView  m_view   = VK_NULL_HANDLE;
};

using ImageViewHandle = IntrusivePtr<ImageView>;

class Image : public IntrusivePtrEnabled<Image, std::default_delete<Image>, MultiThreadCounter>
{
public:
    Image(VkDevice device, VkImage externalImage, const ImageInfo& info);
    ~Image();

    bool             IsValid() const;
    VkImage          GetImage() const { return m_image; }
    VkFormat         GetFormat() const { return m_format; }
    VkExtent2D       GetExtent() const { return m_extent; }
    const ImageView& GetView() const { return *m_view; }

private:
    VkDevice                      m_device          = VK_NULL_HANDLE;
    VkImage                       m_image           = VK_NULL_HANDLE;
    bool                          m_isExternalImage = false;
    VkFormat                      m_format          = VK_FORMAT_UNDEFINED;
    VkExtent2D                    m_extent{};
    VkSurfaceTransformFlagBitsKHR m_transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    VkImageUsageFlags             m_usage     = 0;
    ImageViewHandle               m_view;
};

using ImageHandle = IntrusivePtr<Image>;

}  // namespace spark::rhi
