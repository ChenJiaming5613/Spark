#pragma once

#include "rhi.h"

#include <volk.h>
#include <VkBootstrap.h>

#include <vector>

namespace spark::rhi::vk {

class IWSI;

class SwapChain final : public RefCounter<ISwapChain>
{
public:
    SwapChain(IDevice& device, const SwapChainDesc& desc);
    ~SwapChain();

    bool Acquire(Frame& outFrame, ISemaphore& acquireSemaphore) override;
    bool Present(const Frame& frame, ISemaphore& releaseSemaphore, uint64_t presentId) override;
    bool Resize(uint32_t width, uint32_t height) override;

    bool     NeedsRebuild() const override;
    uint32_t GetImageCount() const override;
    Extent2D GetExtent() const override;

    bool IsValid() const { return m_valid; }

private:
    bool Build(uint32_t width, uint32_t height, VkSwapchainKHR oldSwapchain);
    void ReleaseNative();
    bool CreateSurface();

    IDevice&  m_device;
    IContext& m_context;
    IWindow*  m_window = nullptr;
    IWSI*     m_wsi    = nullptr;

    VkDevice         m_vkDevice         = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice   = VK_NULL_HANDLE;
    VkQueue          m_queue            = VK_NULL_HANDLE;
    VkSurfaceKHR     m_surface          = VK_NULL_HANDLE;
    uint32_t         m_queueFamilyIndex = 0;
    SwapChainFlags   m_flags            = SwapChainFlags::VSync;
    uint32_t         m_textureNum       = 0;
    bool             m_valid            = false;

    vkb::Swapchain             m_swapchain;
    std::vector<VkImage>       m_images;
    std::vector<TextureHandle> m_textures;
    std::vector<TextureLayout> m_layouts;
    uint32_t                   m_width        = 0;
    uint32_t                   m_height       = 0;
    bool                       m_needsRebuild = false;
};

}  // namespace spark::rhi::vk
