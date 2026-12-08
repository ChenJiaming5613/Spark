#include "image.h"
#include "device.h"
#include "utils/log.h"
#include "vma.h"

namespace spark::rhi {

Device* ImageView::GetDevice() const
{
    return m_image != nullptr ? m_image->GetDevice() : nullptr;
}

ImageView::ImageView(VkDevice device, VkImage image, VkFormat format, Image* imageOwner)
    : m_device(device)
    , m_image(imageOwner)
{
    VkImageViewCreateInfo viewInfo{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    viewInfo.image            = image;
    viewInfo.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format           = format;
    viewInfo.subresourceRange = {
        .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};

    if(vkCreateImageView(m_device, &viewInfo, nullptr, &m_view) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateImageView failed.");
    }
}

ImageView::~ImageView()
{
    if(m_device != VK_NULL_HANDLE && m_view != VK_NULL_HANDLE)
    {
        vkDestroyImageView(m_device, m_view, nullptr);
    }
}

Image::Image(VkDevice device, VkImage externalImage, const ImageInfo& info)
    : m_device(device)
    , m_image(externalImage)
    , m_isExternalImage(true)
    , m_format(info.format)
    , m_extent(info.extent)
    , m_usage(info.usage)
{
    m_view = MakeHandle<ImageView>(m_device, m_image, m_format, this);
}

Image::Image(Device* owner, VmaAllocator_T* allocator, VmaAllocation_T* allocation, VkImage image, const ImageInfo& info)
    : m_owner(owner)
    , m_device(owner->GetDevice())
    , m_image(image)
    , m_isExternalImage(false)
    , m_format(info.format)
    , m_extent(info.extent)
    , m_usage(info.usage)
    , m_allocator(allocator)
    , m_allocation(allocation)
{
    m_view = MakeHandle<ImageView>(m_device, m_image, m_format, this);
    if(!m_view || !m_view->IsValid())
    {
        // Roll back the VMA allocation if the default view could not be created.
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
