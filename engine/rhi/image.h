#pragma once

#include <cstdint>
#include <volk.h>
#include "base/intrusive.h"

struct VmaAllocator_T;
struct VmaAllocation_T;

namespace spark::rhi {

class Device;
class Image;
class CommandBuffer;
class RenderPass;

struct ImageCreateInfo
{
    VkFormat          format    = VK_FORMAT_UNDEFINED;
    VkExtent2D        extent    = {};
    VkImageUsageFlags usage     = 0;
    uint32_t          mipLevels = 1;
};

[[nodiscard]] uint32_t           ComputeMipLevels(VkExtent2D extent);
[[nodiscard]] VkImageAspectFlags GetImageAspectMask(VkFormat format);
[[nodiscard]] bool               IsDepthStencilFormat(VkFormat format);

class ImageView : public IntrusivePtrEnabled<ImageView, std::default_delete<ImageView>, MultiThreadCounter>
{
public:
    ImageView(Device& device, VkImage image, VkFormat format, Image* imageOwner, uint32_t levelCount = 1);
    ~ImageView();

    bool               IsValid() const { return m_imageView != VK_NULL_HANDLE; }
    VkImageView        GetView() const { return m_imageView; }
    VkImageAspectFlags GetAspectMask() const { return m_aspectMask; }
    uint32_t           GetLevelCount() const { return m_levelCount; }
    const Image&       GetImage() const { return *m_image; }
    Device*            GetDevice() const;
    uint64_t           GetId() const { return m_imageViewId; }

private:
    Device*            m_device     = nullptr;
    const Image*       m_image      = nullptr;
    VkImageView        m_imageView  = VK_NULL_HANDLE;
    VkImageAspectFlags m_aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    uint32_t           m_levelCount = 1;
    const uint64_t     m_imageViewId;
};

using ImageViewHandle = IntrusivePtr<ImageView>;

class Image : public IntrusivePtrEnabled<Image, std::default_delete<Image>, MultiThreadCounter>
{
public:
    ~Image();

    bool              IsValid() const;
    VkImage           GetImage() const { return m_image; }
    VkFormat          GetFormat() const { return m_format; }
    VkExtent2D        GetExtent() const { return m_extent; }
    uint32_t          GetMipLevels() const { return m_mipLevels; }
    VkExtent2D        GetMipExtent(uint32_t mipLevel) const;
    VkImageUsageFlags GetUsage() const { return m_usage; }
    Device*           GetDevice() const { return m_device; }
    const ImageView&  GetView() const { return *m_view; }

private:
    friend class CommandBuffer;
    friend class Device;
    friend class RenderPass;

    bool          IsSwapchainImage() const { return m_swapchainLayout != VK_IMAGE_LAYOUT_UNDEFINED; }
    VkImageLayout GetSwapchainLayout() const { return m_swapchainLayout; }
    void          SetSwapchainLayout(VkImageLayout layout) { m_swapchainLayout = layout; }

    Image(Device& device, VkImage externalImage, const ImageCreateInfo& imageCreateInfo);
    Image(Device& device, VmaAllocator_T* allocator, VkImage image, VmaAllocation_T* allocation, const ImageCreateInfo& imageCreateInfo);

    Device*           m_device          = nullptr;
    VmaAllocator_T*   m_allocator       = nullptr;
    VkImage           m_image           = VK_NULL_HANDLE;
    VmaAllocation_T*  m_allocation      = nullptr;
    bool              m_isExternalImage = false;
    VkImageLayout     m_swapchainLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkFormat          m_format          = VK_FORMAT_UNDEFINED;
    VkExtent2D        m_extent          = {};
    uint32_t          m_mipLevels       = 1;
    VkImageUsageFlags m_usage           = 0;
    ImageViewHandle   m_view;
};

using ImageHandle = IntrusivePtr<Image>;

}  // namespace spark::rhi
