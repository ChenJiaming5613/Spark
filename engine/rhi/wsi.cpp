#include "wsi.h"
#include <algorithm>
#include "utils/intrusive.h"
#include "utils/log.h"

namespace {

bool QuerySurfaceInfo(VkPhysicalDevice device, VkSurfaceKHR surface, spark::rhi::SurfaceInfo& info)
{
    uint32_t formats = 0;
    uint32_t modes   = 0;
    if(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &info.surfaceCapabilities) != VK_SUCCESS
       || vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formats, nullptr) != VK_SUCCESS || !formats
       || vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modes, nullptr) != VK_SUCCESS || !modes)
        return false;
    info.surfaceFormats.resize(formats);
    info.presentModes.resize(modes);
    if(vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formats, info.surfaceFormats.data()) != VK_SUCCESS
       || vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modes, info.presentModes.data()) != VK_SUCCESS)
        return false;
    info.surfaceFormats.resize(formats);
    info.presentModes.resize(modes);
    return formats && modes;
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
    if(m_device)
    {
        auto device = m_device->GetDevice();
        // An acquired image may have no rendering submission on the error path.
        if(m_device->m_acquireSemaphore)
        {
            VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            VkSubmitInfo         wait{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            wait.waitSemaphoreCount = 1;
            wait.pWaitSemaphores    = &m_device->m_acquireSemaphore->GetSemaphore();
            wait.pWaitDstStageMask  = &stage;
            if(vkQueueSubmit(m_device->GetQueueInfo().queues[static_cast<size_t>(QueueType::Graphics)], 1, &wait, VK_NULL_HANDLE) != VK_SUCCESS)
                SPARK_LOG_ERROR("Failed to drain acquire semaphore.");
        }
        if(vkDeviceWaitIdle(device) != VK_SUCCESS)
            SPARK_LOG_ERROR("Failed to wait for device during cleanup.");
        DestroySwapchain();
    }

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
        DestroySwapchain();
        return false;
    }

    return true;
}

bool WSI::BeginFrame()
{
    if(m_swapchain == VK_NULL_HANDLE || m_swapchainImageIndex != UINT32_MAX)
    {
        return false;
    }

    m_device->NextFrameContext();
    if(!m_device->m_frameReady)
        return false;

    SemaphoreHandle acquireSemaphore = m_device->RequestSemaphore(VK_SEMAPHORE_TYPE_BINARY_KHR);
    if(!acquireSemaphore)
    {
        return false;
    }

    uint32_t imageIndex = UINT32_MAX;
    VkResult result     = vkAcquireNextImageKHR(m_device->GetDevice(), m_swapchain, UINT64_MAX,
                                                acquireSemaphore->GetSemaphore(), VK_NULL_HANDLE, &imageIndex);
    if(result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
    {
        SPARK_LOG_ERROR("[RHI] Swapchain acquire failed ({})", static_cast<int>(result));
        return false;
    }
    m_swapchainImageIndex = imageIndex;
    m_device->SetSwapchainSync(imageIndex, std::move(acquireSemaphore), m_presentWaitSemaphores[imageIndex]);
    return true;
}

bool WSI::EndFrame()
{
    if(m_swapchain == VK_NULL_HANDLE || m_swapchainImageIndex == UINT32_MAX)
        return false;

    auto release = m_device->ConsumeReleaseSemaphore();
    if(!release)
        return false;

    VkPresentInfoKHR presentInfo{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores    = &release->GetSemaphore();
    presentInfo.swapchainCount     = 1;
    presentInfo.pSwapchains        = &m_swapchain;
    presentInfo.pImageIndices      = &m_swapchainImageIndex;
    VkResult result = vkQueuePresentKHR(m_device->GetQueueInfo().queues[static_cast<uint8_t>(QueueType::Graphics)], &presentInfo);
    if(result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR)
    {
        m_swapchainImageIndex = UINT32_MAX;
        return true;
    }

    SPARK_LOG_ERROR("[RHI] Swapchain present failed ({})", static_cast<int>(result));
    return false;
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

    if(m_surface == VK_NULL_HANDLE)
    {
        return false;
    }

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
    if(!QuerySurfaceInfo(m_context->GetPhysicalDevice(), m_surface, surfaceInfo))
        return false;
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

    SPARK_ASSERT(m_swapchain == VK_NULL_HANDLE);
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
    auto alpha                  = surfaceInfo.surfaceCapabilities.supportedCompositeAlpha;
    createInfo.compositeAlpha   = static_cast<VkCompositeAlphaFlagBitsKHR>(alpha & (~alpha + 1u));
    createInfo.presentMode      = presentMode;
    createInfo.clipped          = VK_TRUE;

    if(vkCreateSwapchainKHR(m_context->GetDevice(), &createInfo, nullptr, &m_swapchain) != VK_SUCCESS)
    {
        m_swapchain = VK_NULL_HANDLE;
        SPARK_LOG_ERROR("[RHI] Failed to create swapchain.");
        return false;
    }

    auto device = m_device->GetDevice();
    if(vkGetSwapchainImagesKHR(device, m_swapchain, &imageCount, nullptr) != VK_SUCCESS || !imageCount)
        return false;
    m_swapchainImages.resize(imageCount);
    if(vkGetSwapchainImagesKHR(device, m_swapchain, &imageCount, m_swapchainImages.data()) != VK_SUCCESS)
        return false;
    m_swapchainImages.resize(imageCount);
    if(!m_device->InitSwapchain(m_swapchainImages, surfaceExtent, surfaceFormat.format, createInfo.preTransform,
                                createInfo.imageUsage))
        return false;
    m_presentWaitSemaphores.reserve(imageCount);
    for(uint32_t index = 0; index < imageCount; ++index)
    {
        auto semaphore = m_device->RequestSemaphore(VK_SEMAPHORE_TYPE_BINARY_KHR);
        if(!semaphore)
        {
            SPARK_LOG_ERROR("[RHI] Failed to create present wait semaphore.");
            return false;
        }
        m_presentWaitSemaphores.push_back(std::move(semaphore));
    }
    return true;
}

void WSI::DestroySwapchain()
{
    m_device->CleanupSwapchain();
    if(m_swapchain != VK_NULL_HANDLE)
    {
        vkDestroySwapchainKHR(m_device->GetDevice(), m_swapchain, nullptr);
        m_swapchain = VK_NULL_HANDLE;
    }
    m_swapchainImages.clear();
    m_presentWaitSemaphores.clear();
    m_swapchainImageIndex = UINT32_MAX;
}

}  // namespace spark::rhi
