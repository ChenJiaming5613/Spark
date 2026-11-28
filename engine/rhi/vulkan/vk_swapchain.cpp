#include "vk_swapchain.h"
#include "vk_device.h"

#include <cstdio>
#include <string>

namespace spark::rhi::vk {
namespace {

void LogError(const char* operation, const vkb::Error& error)
{
    fprintf(stderr, "[VulkanSwapChain] %s failed: %s (VkResult=%d)\n", operation, error.type.message().c_str(),
            static_cast<int>(error.vk_result));
    for(const std::string& reason : error.detailed_failure_reasons)
    {
        fprintf(stderr, "  %s\n", reason.c_str());
    }
}

void LogError(const char* operation, std::error_code error)
{
    fprintf(stderr, "[VulkanSwapChain] %s failed: %s\n", operation, error.message().c_str());
}

}  // namespace

SwapChain::SwapChain(const DeviceHandle& device, const SwapChainDesc& desc)
    : m_device(device)
    , m_vkDevice(static_cast<Device*>(device.get())->GetDevice())
    , m_physicalDevice(static_cast<Device*>(device.get())->GetPhysicalDevice())
    , m_queue(static_cast<Device*>(device.get())->GetQueue())
    , m_surface(reinterpret_cast<VkSurfaceKHR>(desc.nativeSurface))
    , m_queueFamilyIndex(static_cast<Device*>(device.get())->GetQueueFamilyIndex())
{
    Build(desc.width, desc.height, VK_NULL_HANDLE);
}

SwapChain::~SwapChain()
{
    Release();
}

bool SwapChain::Build(uint32_t width, uint32_t height, VkSwapchainKHR oldSwapchain)
{
    vkb::SwapchainBuilder builder(m_physicalDevice, m_vkDevice, m_surface, m_queueFamilyIndex, m_queueFamilyIndex);
    builder.set_desired_extent(width, height).set_image_usage_flags(VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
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
    auto           imagesResult = newSwapchain.get_images();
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
        newTextures.push_back(m_device->CreateTextureFromNativeImage(textureDesc, reinterpret_cast<void*>(image),
                                                                     TextureLayout::eUndefined));
    }

    if(m_swapchain.swapchain != VK_NULL_HANDLE)
    {
        vkb::destroy_swapchain(m_swapchain);
    }

    m_swapchain = newSwapchain;
    m_images    = imagesResult.value();
    m_textures  = std::move(newTextures);
    m_layouts.assign(m_textures.size(), TextureLayout::eUndefined);
    m_width  = newSwapchain.extent.width;
    m_height = newSwapchain.extent.height;
    return true;
}

bool SwapChain::Acquire(Frame& outFrame)
{
    uint32_t       imageIndex = 0;
    const VkResult acquireResult =
        vkAcquireNextImageKHR(m_vkDevice, m_swapchain.swapchain, UINT64_MAX, VK_NULL_HANDLE, VK_NULL_HANDLE, &imageIndex);
    if(acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR)
    {
        fprintf(stderr, "[VulkanSwapChain] vkAcquireNextImageKHR failed: %d\n", acquireResult);
        return false;
    }
    if(imageIndex >= m_textures.size())
    {
        fprintf(stderr, "[VulkanSwapChain] image index out of range\n");
        return false;
    }

    outFrame.texture    = m_textures[imageIndex];
    outFrame.layout     = m_layouts[imageIndex];
    outFrame.imageIndex = imageIndex;
    return true;
}

bool SwapChain::Present(const Frame& frame)
{
    if(frame.imageIndex >= m_images.size())
    {
        fprintf(stderr, "[VulkanSwapChain] present image index out of range\n");
        return false;
    }

    const VkSwapchainKHR   swapchain   = m_swapchain.swapchain;
    const VkPresentInfoKHR presentInfo = {
        VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 0, nullptr, 1, &swapchain, &frame.imageIndex, nullptr};
    const VkResult presentResult = vkQueuePresentKHR(m_queue, &presentInfo);
    m_layouts[frame.imageIndex]  = frame.layout;
    if(presentResult != VK_SUCCESS && presentResult != VK_SUBOPTIMAL_KHR)
    {
        fprintf(stderr, "[VulkanSwapChain] vkQueuePresentKHR failed: %d\n", presentResult);
        return false;
    }
    return true;
}

bool SwapChain::Resize(uint32_t width, uint32_t height)
{
    m_device->WaitForIdle();
    m_textures.clear();
    return Build(width, height, m_swapchain.swapchain);
}

uint32_t SwapChain::GetImageCount() const
{
    return static_cast<uint32_t>(m_images.size());
}

uint32_t SwapChain::GetWidth() const
{
    return m_width;
}

uint32_t SwapChain::GetHeight() const
{
    return m_height;
}

void SwapChain::Release()
{
    m_textures.clear();
    m_images.clear();
    m_layouts.clear();
    if(m_swapchain.swapchain != VK_NULL_HANDLE)
    {
        vkb::destroy_swapchain(m_swapchain);
        m_swapchain = vkb::Swapchain{};
    }
}

}  // namespace spark::rhi::vk
