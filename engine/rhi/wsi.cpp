#include "wsi.h"
#include <algorithm>
#include <chrono>
#include <thread>
#include "base/intrusive.h"
#include "base/log.h"
#include "profiler/profiler.h"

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
    constexpr VkFormat preferredFormats[] = {VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB};
    for(VkFormat preferred : preferredFormats)
    {
        for(const auto& availableFormat : availableSurfaceFormats)
        {
            if(availableFormat.format == preferred && availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            {
                if(availableFormat.format == VK_FORMAT_R8G8B8A8_SRGB)
                {
                    SPARK_LOG_INFO("[RHI] Select color Format: VK_FORMAT_R8G8B8A8_SRGB");
                }
                else if(availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB)
                {
                    SPARK_LOG_INFO("[RHI] Select color Format: VK_FORMAT_B8G8R8A8_SRGB");
                }

                return availableFormat;
            }
        }
    }

    return availableSurfaceFormats.front();
}

VkPresentModeKHR ChoosePresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes)
{
    // for(const auto& availablePresentMode : availablePresentModes)
    // {
    //     if(availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR)
    //     {
    //         return availablePresentMode;
    //     }
    // }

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
        if(m_headless)
        {
            m_device->ShutdownOffscreenBackbuffer();
        }
        else
        {
            WaitSwapchainIdle();
            DestroySwapchain();
        }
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
    SPARK_PROFILE_SCOPE("WSI::Init");
    if(!InitContext())
    {
        return false;
    }

    if(!InitDevice())
    {
        return false;
    }

    m_presentWaitEnabled = m_context->GetDeviceFeatures().supportsPresentWait;

    if(m_headless)
        return InitOffscreenOutput();

    if(!InitSwapchain())
    {
        DestroySwapchain();
        return false;
    }

    return true;
}

bool WSI::BeginFrame()
{
    if(m_headless)
    {
        if(!m_device || !m_device->NextFrameContext())
            return false;
        return m_device->BeginOffscreenFrame();
    }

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
        {
            SPARK_PROFILE_SCOPE("WSI::AcquireNextImage");
            result = vkAcquireNextImageKHR(m_device->GetDevice(), m_swapchain, UINT64_MAX, acquireSemaphore->GetSemaphore(),
                                           VK_NULL_HANDLE, &imageIndex);
        }

        // When we render with IDENTITY and let the compositor apply the device
        // rotation, Android reports SUBOPTIMAL because the surface transform
        // differs. That is expected for this path, not a reason to rebuild.
        const bool expectedSuboptimal = result == VK_SUBOPTIMAL_KHR && m_swapchainPreTransform != m_surfaceCurrentTransform;
        if(result == VK_SUBOPTIMAL_KHR && !expectedSuboptimal)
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

bool WSI::EndFrame(CapturedFrame* capture)
{
    if(m_headless)
        return m_device->EndOffscreenFrame(capture);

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

    const uint64_t   presentId = ++m_presentId;
    VkPresentIdKHR   presentIdInfo{.sType = VK_STRUCTURE_TYPE_PRESENT_ID_KHR};
    VkPresentInfoKHR presentInfo{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores    = &renderFinishedSemaphore->GetSemaphore();
    presentInfo.swapchainCount     = 1;
    presentInfo.pSwapchains        = &m_swapchain;
    presentInfo.pImageIndices      = &m_swapchainImageIndex;
    if(m_presentWaitEnabled)
    {
        presentIdInfo.swapchainCount = 1;
        presentIdInfo.pPresentIds    = &presentId;
        presentInfo.pNext            = &presentIdInfo;
    }
    VkResult result = VK_SUCCESS;
    {
        SPARK_PROFILE_SCOPE("WSI::QueuePresent");
        result = vkQueuePresentKHR(presentQueue, &presentInfo);
    }
    m_swapchainImageIndex = UINT32_MAX;
    if(result >= 0)
    {
        m_device->MarkSwapchainPresented();
        if(m_presentWaitEnabled)
            m_lastPresentedId = presentId;
    }

    if(result == VK_SUCCESS)
        return true;

    const bool expectedSuboptimal = result == VK_SUBOPTIMAL_KHR && m_swapchainPreTransform != m_surfaceCurrentTransform;
    if(expectedSuboptimal)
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
    SPARK_PROFILE_SCOPE("WSI::InitContext");
    SPARK_ASSERT(m_wsiPlatform != nullptr);
    const auto instanceExtensions = m_wsiPlatform->GetInstanceExtensions();
    const auto deviceExtensions   = m_wsiPlatform->GetDeviceExtensions();
    m_context                     = spark::MakeHandle<Context>();
    if(!m_context->InitInstance(instanceExtensions.data(), instanceExtensions.size()))
    {
        return false;
    }

    if(!m_headless)
    {
        m_surface = m_wsiPlatform->CreateSurface(m_context->GetInstance());
        if(m_surface == VK_NULL_HANDLE)
        {
            SPARK_LOG_ERROR("[RHI] Failed to create the window surface.");
            return false;
        }
    }

    if(!m_context->InitDevice(deviceExtensions.data(), deviceExtensions.size(), m_surface))
    {
        return false;
    }

    return true;
}

bool WSI::InitDevice()
{
    SPARK_PROFILE_SCOPE("WSI::InitDevice");
    SPARK_ASSERT(m_context);
    SPARK_ASSERT(!m_device);

    m_device = spark::MakeHandle<Device>();
    if(!m_device->SetContext(*m_context))
        return false;
    return true;
}

bool WSI::InitSwapchain()
{
    SPARK_PROFILE_SCOPE("WSI::InitSwapchain");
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
    uint32_t imageCount =
        std::clamp(3U, surfaceInfo.surfaceCapabilities.minImageCount,
                   surfaceInfo.surfaceCapabilities.maxImageCount > 0 ? surfaceInfo.surfaceCapabilities.maxImageCount : UINT32_MAX);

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
    // Render in the surface's own coordinate system and let the compositor apply
    // the device rotation. Using currentTransform here would require every sample
    // to rotate its viewport and projection to match.
    if((surfaceInfo.surfaceCapabilities.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) != 0)
    {
        createInfo.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    }
    else
    {
        createInfo.preTransform = surfaceInfo.surfaceCapabilities.currentTransform;
        SPARK_LOG_WARN("[RHI] IDENTITY preTransform is unsupported; falling back to currentTransform.");
    }
    m_swapchainPreTransform   = createInfo.preTransform;
    m_surfaceCurrentTransform = surfaceInfo.surfaceCapabilities.currentTransform;
    auto alpha                = surfaceInfo.surfaceCapabilities.supportedCompositeAlpha;
    createInfo.compositeAlpha = static_cast<VkCompositeAlphaFlagBitsKHR>(alpha & (~alpha + 1u));
    createInfo.presentMode    = presentMode;
    createInfo.clipped        = VK_TRUE;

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
        auto semaphore = m_device->CreateSemaphore({.semaphoreType = VK_SEMAPHORE_TYPE_BINARY_KHR});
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

bool WSI::InitOffscreenOutput()
{
    SPARK_PROFILE_SCOPE("WSI::InitOffscreenOutput");
    SPARK_ASSERT(m_context);
    SPARK_ASSERT(m_device);

    const VkExtent2D extent{
        .width  = m_wsiPlatform->GetSurfaceWidth(),
        .height = m_wsiPlatform->GetSurfaceHeight(),
    };
    if(extent.width == 0 || extent.height == 0)
    {
        SPARK_LOG_ERROR("[RHI] Offscreen output requires a non-zero extent.");
        return false;
    }

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(m_context->GetPhysicalDevice(), &properties);
    if(extent.width > properties.limits.maxImageDimension2D || extent.height > properties.limits.maxImageDimension2D)
    {
        SPARK_LOG_ERROR("[RHI] Offscreen output extent exceeds the device limit.");
        return false;
    }

    // BGRA8_SRGB is the SDR output used by the window path; RGBA8_SRGB is the fallback.
    const VkFormat candidates[] = {VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB};
    VkFormat       format       = VK_FORMAT_UNDEFINED;
    for(VkFormat candidate : candidates)
    {
        VkFormatProperties formatProperties{};
        vkGetPhysicalDeviceFormatProperties(m_context->GetPhysicalDevice(), candidate, &formatProperties);
        const VkFormatFeatureFlags required = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
        if((formatProperties.optimalTilingFeatures & required) == required)
        {
            format = candidate;
            break;
        }
    }
    if(format == VK_FORMAT_UNDEFINED)
    {
        SPARK_LOG_ERROR("[RHI] No supported SDR format for offscreen output.");
        return false;
    }

    if(!m_device->InitOffscreenBackbuffer(extent, format, m_device->GetFrameContextCount()))
        return false;

    m_swapchainExtent = extent;
    return true;
}

void WSI::DestroySwapchain()
{
    SPARK_PROFILE_SCOPE("WSI::DestroySwapchain");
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
    SPARK_PROFILE_SCOPE("WSI::WaitSwapchainIdle");
    if(!m_device)
        return;

    // An acquired image may have no rendering submission on the error path.
    if(!m_device->DrainPendingAcquire())
        SPARK_LOG_ERROR("Failed to drain acquire semaphore.");

    // vkDeviceWaitIdle() does not guarantee that presentation has consumed the
    // backbuffer. Without this wait, rebuilding during rotation destroys the
    // swapchain while the consumer side still holds its acquired frames.
    if(m_presentWaitEnabled && m_lastPresentedId != 0 && m_swapchain != VK_NULL_HANDLE)
    {
        const VkResult result = vkWaitForPresentKHR(m_device->GetDevice(), m_swapchain, m_lastPresentedId, UINT64_MAX);
        if(result != VK_SUCCESS)
            SPARK_LOG_WARN("[RHI] vkWaitForPresentKHR failed ({}).", static_cast<int>(result));
        m_lastPresentedId = 0;
    }

    m_device->WaitIdle();
}

bool WSI::RebuildSwapchain()
{
    SPARK_PROFILE_SCOPE("WSI::RebuildSwapchain");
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
