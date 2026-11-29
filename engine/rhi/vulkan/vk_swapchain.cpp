#include "vk_swapchain.h"
#include "vk_context.h"
#include "vk_device.h"
#include "vk_queue.h"
#include "vk_semaphore.h"
#include "vk_wsi.h"

#if defined(_WIN32)
#include <vulkan/vulkan_win32.h>
#elif defined(__ANDROID__)
#include <vulkan/vulkan_android.h>
#include <android/native_window.h>
#endif

#include <string>
#include <utility>
#include <utils/log.h>

namespace spark::rhi::vk {
namespace {

void LogError(const char* operation, const vkb::Error& error)
{
    SPARK_LOG_ERROR("[VulkanSwapChain] {} failed: {} (VkResult={})", operation, error.type.message(),
                    static_cast<int>(error.vk_result));
    for(const std::string& reason : error.detailed_failure_reasons)
    {
        SPARK_LOG_ERROR("  {}", reason);
    }
}

void LogError(const char* operation, std::error_code error)
{
    SPARK_LOG_ERROR("[VulkanSwapChain] {} failed: {}", operation, error.message());
}

}  // namespace

SwapChain::SwapChain(IDevice& device, const SwapChainDesc& desc)
    : m_device(device)
    , m_context(device.GetContext())
    , m_window(desc.window)
    , m_wsi(static_cast<Context&>(m_context).GetWSI())
    , m_vkDevice(static_cast<Device&>(device).GetDevice())
    , m_physicalDevice(static_cast<Context&>(m_context).GetVkPhysicalDevice())
    , m_flags(desc.flags)
    , m_textureNum(desc.textureNum)
{
    IQueue*      presentQueue = desc.presentQueue ? desc.presentQueue : &m_context.GetQueue(QueueType::Graphics);
    const Queue& queue        = static_cast<const Queue&>(*presentQueue);
    m_queue                   = queue.GetQueue();
    m_queueFamilyIndex        = queue.GetFamilyIndex();

    if(!m_window)
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] SwapChainDesc.window is null");
        return;
    }

    if(!CreateSurface())
    {
        return;
    }

    m_valid = Build(desc.width, desc.height, VK_NULL_HANDLE);
}

SwapChain::~SwapChain()
{
    ReleaseNative();
}

bool SwapChain::CreateSurface()
{
    const VkInstance instance = static_cast<Context&>(m_context).GetVkInstance();
    if(instance == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] Vulkan instance is unavailable");
        return false;
    }

    if(m_wsi)
    {
        m_surface = m_wsi->CreateVulkanSurface(instance);
        if(m_surface == VK_NULL_HANDLE)
        {
            SPARK_LOG_ERROR("[VulkanSwapChain] IWSI::CreateVulkanSurface failed");
            return false;
        }
        return true;
    }

    void* nativeWindow = m_window ? m_window->GetNativeWindow() : nullptr;
    if(nativeWindow == nullptr)
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] native window is unavailable");
        return false;
    }

#if defined(_WIN32)
    const VkWin32SurfaceCreateInfoKHR surfaceInfo = {VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, nullptr, 0,
                                                     nullptr, reinterpret_cast<HWND>(nativeWindow)};
    if(vkCreateWin32SurfaceKHR(instance, &surfaceInfo, nullptr, &m_surface) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] vkCreateWin32SurfaceKHR failed");
        return false;
    }
    return true;
#elif defined(__ANDROID__)
    const VkAndroidSurfaceCreateInfoKHR surfaceInfo = {VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR, nullptr, 0,
                                                       reinterpret_cast<ANativeWindow*>(nativeWindow)};
    const VkResult                      result = vkCreateAndroidSurfaceKHR(instance, &surfaceInfo, nullptr, &m_surface);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] vkCreateAndroidSurfaceKHR failed: {}", static_cast<int>(result));
        return false;
    }
    return true;
#else
    SPARK_LOG_ERROR("[VulkanSwapChain] native surface creation is not implemented on this platform");
    return false;
#endif
}

bool SwapChain::Build(uint32_t width, uint32_t height, VkSwapchainKHR oldSwapchain)
{
    m_textures.clear();
    m_images.clear();
    m_layouts.clear();

    vkb::SwapchainBuilder builder(m_physicalDevice, m_vkDevice, m_surface, m_queueFamilyIndex, m_queueFamilyIndex);
    builder.set_desired_format({VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR})
        .set_desired_extent(width, height)
        .set_image_usage_flags(VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)
        .set_desired_present_mode(HasFlag(m_flags, SwapChainFlags::VSync) ? VK_PRESENT_MODE_FIFO_KHR : VK_PRESENT_MODE_IMMEDIATE_KHR);
    if(m_textureNum > 0)
    {
        builder.set_desired_min_image_count(m_textureNum);
    }
    if(oldSwapchain != VK_NULL_HANDLE)
    {
        builder.set_old_swapchain(oldSwapchain);
    }

    auto swapchainResult = builder.build();
    if(!swapchainResult)
    {
        LogError("SwapchainBuilder::build", swapchainResult.error());
        return false;
    }

    vkb::Swapchain newSwapchain = swapchainResult.value();
    SPARK_LOG_INFO("[VulkanSwapChain] Swapchain format={}, colorSpace={}",
                   static_cast<int32_t>(newSwapchain.image_format), static_cast<int32_t>(newSwapchain.color_space));
    if(newSwapchain.image_format != VK_FORMAT_B8G8R8A8_UNORM)
    {
        SPARK_LOG_WARN("[VulkanSwapChain] Requested VK_FORMAT_B8G8R8A8_UNORM but got format={}, falling back to a supported surface format",
                       static_cast<int32_t>(newSwapchain.image_format));
    }
    auto imagesResult = newSwapchain.get_images();
    if(!imagesResult)
    {
        LogError("Swapchain::get_images", imagesResult.error());
        vkb::destroy_swapchain(newSwapchain);
        return false;
    }

    std::vector<TextureHandle> newTextures;
    newTextures.reserve(imagesResult.value().size());
    for(VkImage image : imagesResult.value())
    {
        TextureDesc textureDesc;
        textureDesc.width  = newSwapchain.extent.width;
        textureDesc.height = newSwapchain.extent.height;
        textureDesc.format = static_cast<int32_t>(newSwapchain.image_format);
        newTextures.push_back(m_device.CreateTextureFromNativeImage(textureDesc, reinterpret_cast<void*>(image),
                                                                    TextureLayout::Undefined));
    }

    if(m_swapchain.swapchain != VK_NULL_HANDLE)
    {
        vkb::destroy_swapchain(m_swapchain);
    }

    m_swapchain = newSwapchain;
    m_images    = imagesResult.value();
    m_textures  = std::move(newTextures);
    m_layouts.assign(m_textures.size(), TextureLayout::Undefined);
    m_width  = newSwapchain.extent.width;
    m_height = newSwapchain.extent.height;
    return true;
}

bool SwapChain::Acquire(Frame& outFrame, ISemaphore& acquireSemaphore)
{
    VkSemaphore semaphore = static_cast<Semaphore&>(acquireSemaphore).GetSemaphore();
    if(semaphore == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] acquire semaphore is invalid");
        return false;
    }

    uint32_t       imageIndex = 0;
    const VkResult result =
        vkAcquireNextImageKHR(m_vkDevice, m_swapchain.swapchain, UINT64_MAX, semaphore, VK_NULL_HANDLE, &imageIndex);
    if(result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
    {
        m_needsRebuild = true;
        SPARK_LOG_ERROR("[VulkanSwapChain] vkAcquireNextImageKHR failed: {}", static_cast<int>(result));
        return false;
    }
    if(result == VK_SUBOPTIMAL_KHR)
    {
        m_needsRebuild = true;
    }
    if(imageIndex >= m_textures.size())
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] image index out of range");
        return false;
    }

    outFrame.texture    = m_textures[imageIndex];
    outFrame.layout     = m_layouts[imageIndex];
    outFrame.imageIndex = imageIndex;
    return true;
}

bool SwapChain::Present(const Frame& frame, ISemaphore& releaseSemaphore, uint64_t presentId)
{
    (void)presentId;

    if(frame.imageIndex >= m_images.size())
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] invalid present frame");
        return false;
    }

    VkSemaphore semaphore = static_cast<Semaphore&>(releaseSemaphore).GetSemaphore();
    if(semaphore == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("[VulkanSwapChain] release semaphore is invalid");
        return false;
    }

    const VkSwapchainKHR   swapchain   = m_swapchain.swapchain;
    const VkPresentInfoKHR presentInfo = {
        VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &semaphore, 1, &swapchain, &frame.imageIndex, nullptr};
    const VkResult result       = vkQueuePresentKHR(m_queue, &presentInfo);
    m_layouts[frame.imageIndex] = frame.layout;

    if(result == VK_SUBOPTIMAL_KHR)
    {
        m_needsRebuild = true;
        return true;
    }
    if(result != VK_SUCCESS)
    {
        m_needsRebuild = true;
        SPARK_LOG_ERROR("[VulkanSwapChain] vkQueuePresentKHR failed: {}", static_cast<int>(result));
        return false;
    }
    return true;
}

bool SwapChain::Resize(uint32_t width, uint32_t height)
{
    m_device.WaitIdle();

    m_textures.clear();
    m_images.clear();
    m_layouts.clear();

    if(m_swapchain.swapchain != VK_NULL_HANDLE)
    {
        vkb::destroy_swapchain(m_swapchain);
        m_swapchain = vkb::Swapchain{};
    }

    if(m_surface != VK_NULL_HANDLE)
    {
        const VkInstance instance = static_cast<Context&>(m_context).GetVkInstance();
        if(m_wsi)
        {
            m_wsi->DestroyVulkanSurface(instance, m_surface);
        }
        else
        {
            vkDestroySurfaceKHR(instance, m_surface, nullptr);
        }
        m_surface = VK_NULL_HANDLE;
    }

    if(!CreateSurface())
    {
        return false;
    }

    if(!Build(width, height, VK_NULL_HANDLE))
    {
        return false;
    }

    m_valid        = true;
    m_needsRebuild = false;
    if(m_window)
    {
        m_window->NotifySwapChainSize(m_width, m_height);
    }
    return true;
}

bool SwapChain::NeedsRebuild() const
{
    return m_needsRebuild;
}

uint32_t SwapChain::GetImageCount() const
{
    return static_cast<uint32_t>(m_images.size());
}

Extent2D SwapChain::GetExtent() const
{
    return {m_width, m_height};
}

void SwapChain::ReleaseNative()
{
    m_textures.clear();
    m_images.clear();
    m_layouts.clear();

    if(m_swapchain.swapchain != VK_NULL_HANDLE)
    {
        vkb::destroy_swapchain(m_swapchain);
        m_swapchain = vkb::Swapchain{};
    }

    if(m_surface != VK_NULL_HANDLE)
    {
        const VkInstance instance = static_cast<Context&>(m_context).GetVkInstance();
        if(m_wsi)
        {
            m_wsi->DestroyVulkanSurface(instance, m_surface);
        }
        else
        {
            vkDestroySurfaceKHR(instance, m_surface, nullptr);
        }
        m_surface = VK_NULL_HANDLE;
    }

    m_valid = false;
}

}  // namespace spark::rhi::vk
