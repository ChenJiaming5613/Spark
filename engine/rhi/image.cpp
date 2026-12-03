#include "image.h"
#include "device.h"

namespace spark::rhi {

ImageView::~ImageView()
{
    if(m_view != VK_NULL_HANDLE)
        vkDestroyImageView(m_device->GetDevice(), m_view, nullptr);
}

}  // namespace spark::rhi
