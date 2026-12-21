#include "image.h"
#include <algorithm>
#include "device.h"
#include "base/log.h"
#include "vma.h"

namespace spark::rhi {

uint32_t ComputeMipLevels(VkExtent2D extent)
{
    if(extent.width == 0 || extent.height == 0)
        return 0;

    uint32_t maxDim = std::max(extent.width, extent.height);
    uint32_t levels = 1;
    while(maxDim > 1U)
    {
        maxDim >>= 1U;
        ++levels;
    }
    return levels;
}

VkImageAspectFlags GetImageAspectMask(VkFormat format)
{
    switch(format)
    {
        case VK_FORMAT_X8_D24_UNORM_PACK32:
        case VK_FORMAT_D16_UNORM:
        case VK_FORMAT_D32_SFLOAT:
            return VK_IMAGE_ASPECT_DEPTH_BIT;
        case VK_FORMAT_D16_UNORM_S8_UINT:
        case VK_FORMAT_D24_UNORM_S8_UINT:
        case VK_FORMAT_D32_SFLOAT_S8_UINT:
            return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
        case VK_FORMAT_S8_UINT:
            return VK_IMAGE_ASPECT_STENCIL_BIT;
        default:
            return VK_IMAGE_ASPECT_COLOR_BIT;
    }
}

bool IsDepthStencilFormat(VkFormat format)
{
    return (GetImageAspectMask(format) & (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)) != 0;
}

Device* ImageView::GetDevice() const
{
    return m_device;
}

ImageView::ImageView(Device& device, VkImage image, VkFormat format, Image* imageOwner, uint32_t levelCount)
    : m_device(&device)
    , m_image(imageOwner)
    , m_aspectMask(GetImageAspectMask(format))
    , m_levelCount(levelCount)
    , m_imageViewId(device.AllocateImageViewId())
{
    VkImageViewCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    createInfo.image            = image;
    createInfo.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    createInfo.format           = format;
    createInfo.subresourceRange = {
        .aspectMask     = m_aspectMask,
        .baseMipLevel   = 0,
        .levelCount     = m_levelCount,
        .baseArrayLayer = 0,
        .layerCount     = 1,
    };

    if(vkCreateImageView(m_device->GetDevice(), &createInfo, nullptr, &m_imageView) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateImageView failed.");
    }
}

ImageView::~ImageView()
{
    if(m_device != nullptr && m_imageView != VK_NULL_HANDLE)
    {
        vkDestroyImageView(m_device->GetDevice(), m_imageView, nullptr);
    }
}

Image::Image(Device& device, VkImage externalImage, const ImageCreateInfo& imageCreateInfo)
    : m_device(&device)
    , m_image(externalImage)
    , m_isExternalImage(true)
    , m_format(imageCreateInfo.format)
    , m_extent(imageCreateInfo.extent)
    , m_mipLevels(imageCreateInfo.mipLevels == 0 ? ComputeMipLevels(imageCreateInfo.extent) : imageCreateInfo.mipLevels)
    , m_usage(imageCreateInfo.usage)
{
    m_view = MakeHandle<ImageView>(device, m_image, m_format, this, m_mipLevels);
    if(!m_view || !m_view->IsValid())
    {
        m_view.Reset();
    }
}

Image::Image(Device& device, VmaAllocator_T* allocator, VkImage image, VmaAllocation_T* allocation, const ImageCreateInfo& imageCreateInfo)
    : m_device(&device)
    , m_allocator(allocator)
    , m_image(image)
    , m_allocation(allocation)
    , m_format(imageCreateInfo.format)
    , m_extent(imageCreateInfo.extent)
    , m_mipLevels(imageCreateInfo.mipLevels == 0 ? ComputeMipLevels(imageCreateInfo.extent) : imageCreateInfo.mipLevels)
    , m_usage(imageCreateInfo.usage)
{
    m_view = MakeHandle<ImageView>(device, m_image, m_format, this, m_mipLevels);
    if(!m_view || !m_view->IsValid())
    {
        m_view.Reset();
        vmaDestroyImage(m_allocator, m_image, m_allocation);
        m_allocator  = nullptr;
        m_allocation = nullptr;
        m_image      = VK_NULL_HANDLE;
    }
}

Image::~Image()
{
    m_view.Reset();
    if(!m_isExternalImage && m_allocator != nullptr && m_allocation != nullptr && m_image != VK_NULL_HANDLE)
    {
        vmaDestroyImage(m_allocator, m_image, m_allocation);
    }
}

bool Image::IsValid() const
{
    return m_image != VK_NULL_HANDLE && m_view && m_view->IsValid();
}

VkExtent2D Image::GetMipExtent(uint32_t mipLevel) const
{
    if(mipLevel >= m_mipLevels)
        return {};
    return {std::max(1U, m_extent.width >> mipLevel), std::max(1U, m_extent.height >> mipLevel)};
}

}  // namespace spark::rhi
