#include "wsi.h"
#include "utils/intrusive.h"
#include "utils/log.h"

namespace spark::rhi {

void WSIPlatform::DestroySurface(VkInstance instance, VkSurfaceKHR surface)
{
    vkDestroySurfaceKHR(instance, surface, nullptr);
}

WSI::~WSI()
{
    m_device.Reset();

    if(m_surface != VK_NULL_HANDLE)
    {
        m_wsiPlatform->DestroySurface(m_context->GetInstance(), m_surface);
        m_surface = VK_NULL_HANDLE;
    }

    m_context.Reset();
}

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
    SPARK_ASSERT(m_wsiPlatform != nullptr);
    const auto instanceExtensions = m_wsiPlatform->GetInstanceExtensions();
    const auto deviceExtensions   = m_wsiPlatform->GetDeviceExtensions();
    m_context                     = spark::MakeHandle<Context>();
    if(!m_context->InitInstance(instanceExtensions.data(), instanceExtensions.size()))
    {
        return false;
    }

    m_surface = m_wsiPlatform->CreateSurface(m_context->GetInstance());

    if(!m_context->InitDevice(deviceExtensions.data(), deviceExtensions.size(), m_surface))
    {
        return false;
    }

    return true;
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