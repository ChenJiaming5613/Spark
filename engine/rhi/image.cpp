#include "image.h"
#include "utils/log.h"

namespace spark::rhi {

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
    , m_transform(info.transform)
    , m_usage(info.usage)
{
    m_view = MakeHandle<ImageView>(m_device, m_image, m_format, this);
}

Image::~Image()
{
    m_view.Reset();
    if(!m_isExternalImage && m_device != VK_NULL_HANDLE && m_image != VK_NULL_HANDLE)
    {
        vkDestroyImage(m_device, m_image, nullptr);
    }
}

bool Image::IsValid() const
{
    return m_image != VK_NULL_HANDLE && m_view && m_view->IsValid();
}

}  // namespace spark::rhi
