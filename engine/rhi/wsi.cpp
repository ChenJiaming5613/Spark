#include "wsi.h"

namespace spark::rhi {

void WSIPlatform::DestroySurface(VkInstance instance, VkSurfaceKHR surface)
{
    vkDestroySurfaceKHR(instance, surface, nullptr);
}

WSI::~WSI() {}

bool WSI::Init()
{
    if(!InitContext())
    {
        return false;
    }

    if(!InitDevice())
    {
        return false;
    }

    if(!InitSurfaceAndSwapchain())
    {
        return false;
    }

    return true;
}

bool WSI::InitContext()
{
    return false;
}

bool WSI::InitDevice()
{
    return false;
}

bool WSI::InitSurfaceAndSwapchain()
{
    return false;
}

}  // namespace spark::rhi