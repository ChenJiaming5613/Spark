#include "wsi.h"
#include <algorithm>
#include "utils/intrusive.h"
#include "utils/log.h"

namespace {

void QuerySurfaceInfo(VkPhysicalDevice device, VkSurfaceKHR surface, spark::rhi::SurfaceInfo& surfaceInfo)
{
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &surfaceInfo.surfaceCapabilities);

    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr);

    if(formatCount != 0)
    {
        surfaceInfo.surfaceFormats.resize(formatCount);
        vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, surfaceInfo.surfaceFormats.data());
    }

    uint32_t presentModeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, nullptr);

    if(presentModeCount != 0)
    {
        surfaceInfo.presentModes.resize(presentModeCount);
        vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &presentModeCount, surfaceInfo.presentModes.data());
    }
}

VkSurfaceFormatKHR ChooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableSurfaceFormats)
{
    for(const auto& availableFormat : availableSurfaceFormats)
    {
        if(availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB && availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        {
            return availableFormat;
        }
    }

    return availableSurfaceFormats.front();
}

VkPresentModeKHR ChoosePresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes)
{
    for(const auto& availablePresentMode : availablePresentModes)
    {
        if(availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR)
        {
            return availablePresentMode;
        }
    }

    return VK_PRESENT_MODE_FIFO_KHR;
}

VkExtent2D ChooseSurfaceExtent(const VkSurfaceCapabilitiesKHR& surfaceCapabilities, VkExtent2D actualSurfaceExtent)
{
    if(surfaceCapabilities.currentExtent.width != std::numeric_limits<uint32_t>::max())
    {
        return surfaceCapabilities.currentExtent;
    }

    actualSurfaceExtent.width  = std::clamp(actualSurfaceExtent.width, surfaceCapabilities.minImageExtent.width,
                                            surfaceCapabilities.maxImageExtent.width);
    actualSurfaceExtent.height = std::clamp(actualSurfaceExtent.height, surfaceCapabilities.minImageExtent.height,
                                            surfaceCapabilities.maxImageExtent.height);
    return actualSurfaceExtent;
}

}  // namespace

namespace spark::rhi {

void WSIPlatform::DestroySurface(VkInstance instance, VkSurfaceKHR surface)
{
    vkDestroySurfaceKHR(instance, surface, nullptr);
}

WSI::~WSI()
{
    vkDestroySwapchainKHR(m_context->GetDevice(), m_swapchain, nullptr);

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

    if(!InitSwapchain())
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
    SPARK_ASSERT(m_context);
    SPARK_ASSERT(!m_device);

    m_device = spark::MakeHandle<Device>();
    m_device->SetContext(*m_context);
    return true;
}

bool WSI::InitSwapchain()
{
    SPARK_ASSERT(m_context);
    SPARK_ASSERT(m_device);

    SurfaceInfo surfaceInfo;
    QuerySurfaceInfo(m_context->GetPhysicalDevice(), m_surface, surfaceInfo);
    const VkSurfaceFormatKHR surfaceFormat = ChooseSurfaceFormat(surfaceInfo.surfaceFormats);
    const VkPresentModeKHR   presentMode   = ChoosePresentMode(surfaceInfo.presentModes);
    const VkExtent2D         surfaceExtent =
        ChooseSurfaceExtent(surfaceInfo.surfaceCapabilities, {
                                                                 .width  = m_wsiPlatform->GetSurfaceWidth(),
                                                                 .height = m_wsiPlatform->GetSurfaceHeight(),
                                                             });
    uint32_t imageCount = surfaceInfo.surfaceCapabilities.minImageCount + 1;
    if(surfaceInfo.surfaceCapabilities.maxImageCount > 0 && imageCount > surfaceInfo.surfaceCapabilities.maxImageCount)
    {
        imageCount = surfaceInfo.surfaceCapabilities.maxImageCount;
    }

    VkSwapchainKHR           oldSwapchain = m_swapchain;
    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType            = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface          = m_surface;
    createInfo.minImageCount    = imageCount;
    createInfo.imageFormat      = surfaceFormat.format;
    createInfo.imageColorSpace  = surfaceFormat.colorSpace;
    createInfo.imageExtent      = surfaceExtent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage       = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    createInfo.preTransform     = surfaceInfo.surfaceCapabilities.currentTransform;
    createInfo.compositeAlpha   = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode      = presentMode;
    createInfo.clipped          = VK_TRUE;
    createInfo.oldSwapchain     = oldSwapchain;

    if(vkCreateSwapchainKHR(m_context->GetDevice(), &createInfo, nullptr, &m_swapchain) != VK_SUCCESS)
    {
        m_swapchain = VK_NULL_HANDLE;
        SPARK_LOG_ERROR("[RHI] Failed to create swapchain.");
        return false;
    }

    vkGetSwapchainImagesKHR(m_context->GetDevice(), m_swapchain, &imageCount, nullptr);
    m_swapchainImages.resize(imageCount);
    m_renderFinishedSemaphores.resize(imageCount);
    vkGetSwapchainImagesKHR(m_context->GetDevice(), m_swapchain, &imageCount, m_swapchainImages.data());

    return true;
}

}  // namespace spark::rhi