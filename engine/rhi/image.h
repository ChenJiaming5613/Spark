#pragma once

#include <volk.h>
#include "utils/intrusive.h"

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace spark::rhi {

class Device;
class Image;

struct ImageDesc
{
    VkFormat          format = VK_FORMAT_UNDEFINED;
    VkExtent2D        extent = {};
    VkImageUsageFlags usage  = 0;
};

class ImageView : public IntrusivePtrEnabled<ImageView, std::default_delete<ImageView>, MultiThreadCounter>
{
public:
    ImageView(Device& device, VkImage image, VkFormat format, Image* imageOwner);
    ~ImageView();

    bool         IsValid() const { return m_imageView != VK_NULL_HANDLE; }
    VkImageView  GetView() const { return m_imageView; }
    const Image& GetImage() const { return *m_image; }
    Device*      GetDevice() const;

private:
    Device*      m_device    = nullptr;
    const Image* m_image     = nullptr;
    VkImageView  m_imageView = VK_NULL_HANDLE;
};

using ImageViewHandle = IntrusivePtr<ImageView>;

class Image : public IntrusivePtrEnabled<Image, std::default_delete<Image>, MultiThreadCounter>
{
public:
    Image(Device& device, VkImage externalImage, const ImageDesc& info);
    ~Image();

    bool              IsValid() const;
    VkImage           GetImage() const { return m_image; }
    VkFormat          GetFormat() const { return m_format; }
    VkExtent2D        GetExtent() const { return m_extent; }
    VkImageUsageFlags GetUsage() const { return m_usage; }
    Device*           GetDevice() const { return m_device; }
    const ImageView&  GetView() const { return *m_view; }

private:
    friend class Device;

    Image(Device& device, VmaAllocator_T* allocator, VkImage image, VmaAllocation_T* allocation, const ImageDesc& info);

    Device*           m_device          = nullptr;
    VmaAllocator_T*   m_allocator       = nullptr;
    VkImage           m_image           = VK_NULL_HANDLE;
    VmaAllocation_T*  m_allocation      = nullptr;
    bool              m_isExternalImage = false;
    VkFormat          m_format          = VK_FORMAT_UNDEFINED;
    VkExtent2D        m_extent          = {};
    VkImageUsageFlags m_usage           = 0;
    ImageViewHandle   m_view;
};

using ImageHandle = IntrusivePtr<Image>;

}  // namespace spark::rhi
