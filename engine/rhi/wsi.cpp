#include "wsi.h"
#include <algorithm>
#include <chrono>
#include <thread>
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

bool IsSurfaceSuspended(const VkSurfaceCapabilitiesKHR& surfaceCapabilities)
{
    // A zero extent on either axis (minimized window or dragged to zero size) cannot host a swapchain.
    return (surfaceCapabilities.maxImageExtent.width == 0 && surfaceCapabilities.maxImageExtent.height == 0)
           || surfaceCapabilities.currentExtent.width == 0 || surfaceCapabilities.currentExtent.height == 0;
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
        WaitSwapchainIdle();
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

    if(!m_device->NextFrameContext())
        return false;

    const bool resizeRequested = m_wsiPlatform->ConsumeResizeRequest();
    if(m_swapchainDirty || resizeRequested)
    {
        if(!RebuildSwapchain())
            return false;
    }

    VkResult result;
    do
    {
        SemaphoreHandle acquireSemaphore = m_device->GetRenderAcquireSemaphore();
        if(!acquireSemaphore || !acquireSemaphore->IsValid())
            return false;

        uint32_t imageIndex = UINT32_MAX;
        result = vkAcquireNextImageKHR(m_device->GetDevice(), m_swapchain, UINT64_MAX, acquireSemaphore->GetSemaphore(),
                                       VK_NULL_HANDLE, &imageIndex);

        if(result == VK_SUBOPTIMAL_KHR)
        {
            SPARK_LOG_WARN("[RHI] Swapchain acquire is suboptimal; rebuilding next frame.");
            m_swapchainDirty = true;
        }

        if(result >= 0)
        {
            SPARK_ASSERT(imageIndex < m_renderFinishedSemaphores.size());
            m_swapchainImageIndex = imageIndex;
            m_device->SetSwapchainImageIndex(imageIndex);
            m_device->SetRenderFinishedSemaphore(m_renderFinishedSemaphores[imageIndex]);
            return true;
        }

        const bool isOutOfDate = result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT;
        if(isOutOfDate)
        {
            acquireSemaphore.Reset();
            SPARK_LOG_WARN("[RHI] Swapchain is out of date; rebuilding.");
            if(!RebuildSwapchain())
                return false;
        }
        else
        {
            SPARK_LOG_ERROR("[RHI] Swapchain acquire failed ({})", static_cast<int>(result));
            return false;
        }
    } while(result < 0);

    return true;
}

bool WSI::EndFrame()
{
    if(m_swapchain == VK_NULL_HANDLE || m_swapchainImageIndex == UINT32_MAX)
        return false;

    if(!m_device->FlushFrameSubmission())
        return false;

    if(!m_device->HasSubmittedSwapchainWork())
    {
        SPARK_LOG_ERROR("[RHI] Backbuffer work was not submitted.");
        return false;
    }

    VkQueue presentQueue = m_device->GetPresentQueue();
    if(presentQueue == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("[RHI] No presentable graphics queue available.");
        return false;
    }

    if(m_swapchainImageIndex >= m_renderFinishedSemaphores.size() || !m_renderFinishedSemaphores[m_swapchainImageIndex]
       || !m_renderFinishedSemaphores[m_swapchainImageIndex]->IsValid())
    {
        SPARK_LOG_ERROR("[RHI] Release semaphore is not available.");
        return false;
    }
    const SemaphoreHandle& renderFinishedSemaphore = m_renderFinishedSemaphores[m_swapchainImageIndex];

    VkPresentInfoKHR presentInfo{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores    = &renderFinishedSemaphore->GetSemaphore();
    presentInfo.swapchainCount     = 1;
    presentInfo.pSwapchains        = &m_swapchain;
    presentInfo.pImageIndices      = &m_swapchainImageIndex;
    VkResult result                = vkQueuePresentKHR(presentQueue, &presentInfo);
    m_swapchainImageIndex          = UINT32_MAX;
    if(result >= 0)
        m_device->MarkSwapchainPresented();

    if(result == VK_SUCCESS)
        return true;

    if(result == VK_SUBOPTIMAL_KHR || result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT)
    {
        SPARK_LOG_WARN("[RHI] Swapchain present requires rebuild.");
        m_swapchainDirty = true;
        return true;
    }

    SPARK_LOG_ERROR("[RHI] Swapchain present failed.");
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
    if(!m_device->SetContext(*m_context))
        return false;
    return true;
}

bool WSI::InitSwapchain()
{
    SPARK_ASSERT(m_context);
    SPARK_ASSERT(m_device);

    SurfaceInfo surfaceInfo;
    if(!QuerySurfaceInfo(m_context->GetPhysicalDevice(), m_surface, surfaceInfo))
        return false;

    // Windows reports zero extents when the window is minimized or dragged to zero size. The surface cannot
    // host a swapchain in that state, so pump events and wait until the platform reports a usable size again.
    if(IsSurfaceSuspended(surfaceInfo.surfaceCapabilities))
    {
        SPARK_LOG_WARN("[RHI] Swapchain suspended while the window is minimized; waiting for restore.");
        do
        {
            if(!m_wsiPlatform->PollEvents())
                return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if(!QuerySurfaceInfo(m_context->GetPhysicalDevice(), m_surface, surfaceInfo))
                return false;
        } while(IsSurfaceSuspended(surfaceInfo.surfaceCapabilities));
        SPARK_LOG_INFO("[RHI] Swapchain restore detected; resuming initialization.");
    }

    const VkSurfaceFormatKHR surfaceFormat = ChooseSurfaceFormat(surfaceInfo.surfaceFormats);
    const VkPresentModeKHR   presentMode   = ChoosePresentMode(surfaceInfo.presentModes);
    VkExtent2D               surfaceExtent =
        ChooseSurfaceExtent(surfaceInfo.surfaceCapabilities, {
                                                                 .width  = m_wsiPlatform->GetSurfaceWidth(),
                                                                 .height = m_wsiPlatform->GetSurfaceHeight(),
                                                             });
    m_swapchainExtent = surfaceExtent;

    // Resize events pumped while waiting for restore are already reflected in surfaceExtent.
    m_wsiPlatform->ConsumeResizeRequest();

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
    {
        DestroySwapchain();
        return false;
    }
    m_swapchainImages.resize(imageCount);
    if(vkGetSwapchainImagesKHR(device, m_swapchain, &imageCount, m_swapchainImages.data()) != VK_SUCCESS)
    {
        DestroySwapchain();
        return false;
    }
    m_swapchainImages.resize(imageCount);
    if(!m_device->RegisterSwapchainImages(m_swapchainImages, surfaceExtent, surfaceFormat.format, createInfo.imageUsage,
                                          VK_IMAGE_LAYOUT_PRESENT_SRC_KHR))
    {
        DestroySwapchain();
        return false;
    }
    m_renderFinishedSemaphores.clear();
    m_renderFinishedSemaphores.reserve(imageCount);
    for(uint32_t i = 0; i < imageCount; ++i)
    {
        auto semaphore = m_device->CreateSemaphore(VK_SEMAPHORE_TYPE_BINARY_KHR);
        if(!semaphore || !semaphore->IsValid())
        {
            SPARK_LOG_ERROR("[RHI] Failed to create release semaphore.");
            DestroySwapchain();
            return false;
        }
        m_renderFinishedSemaphores.push_back(std::move(semaphore));
    }
    return true;
}

void WSI::DestroySwapchain()
{
    m_device->UnregisterSwapchainImages();
    if(m_swapchain != VK_NULL_HANDLE)
    {
        vkDestroySwapchainKHR(m_device->GetDevice(), m_swapchain, nullptr);
        m_swapchain = VK_NULL_HANDLE;
    }
    m_swapchainImages.clear();
    m_renderFinishedSemaphores.clear();
    m_swapchainImageIndex = UINT32_MAX;
}

void WSI::WaitSwapchainIdle()
{
    if(!m_device)
        return;

    // An acquired image may have no rendering submission on the error path.
    if(!m_device->DrainPendingAcquire())
        SPARK_LOG_ERROR("Failed to drain acquire semaphore.");
    m_device->WaitIdle();
}

bool WSI::RebuildSwapchain()
{
    WaitSwapchainIdle();
    DestroySwapchain();
    if(!InitSwapchain())
    {
        DestroySwapchain();
        return false;
    }

    m_swapchainDirty = false;
    return true;
}

}  // namespace spark::rhi
