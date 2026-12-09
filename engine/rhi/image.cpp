#include "image.h"
#include "device.h"
#include "utils/log.h"
#include "vma.h"

namespace spark::rhi {

Device* ImageView::GetDevice() const
{
    return m_device;
}

ImageView::ImageView(Device& device, VkImage image, VkFormat format, Image* imageOwner)
    : m_device(&device)
    , m_image(imageOwner)
    , m_imageViewId(device.AllocateImageViewId())
{
    VkImageViewCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    createInfo.image            = image;
    createInfo.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    createInfo.format           = format;
    createInfo.subresourceRange = {
        .aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT,
        .baseMipLevel   = 0,
        .levelCount     = 1,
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

Image::Image(Device& device, VkImage externalImage, const ImageDesc& info)
    : m_device(&device)
    , m_image(externalImage)
    , m_isExternalImage(true)
    , m_format(info.format)
    , m_extent(info.extent)
    , m_usage(info.usage)
{
    m_view = MakeHandle<ImageView>(device, m_image, m_format, this);
    if(!m_view || !m_view->IsValid())
    {
        m_view.Reset();
    }
}

Image::Image(Device& device, VmaAllocator_T* allocator, VkImage image, VmaAllocation_T* allocation, const ImageDesc& info)
    : m_device(&device)
    , m_allocator(allocator)
    , m_image(image)
    , m_allocation(allocation)
    , m_format(info.format)
    , m_extent(info.extent)
    , m_usage(info.usage)
{
    m_view = MakeHandle<ImageView>(device, m_image, m_format, this);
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

}  // namespace spark::rhi
