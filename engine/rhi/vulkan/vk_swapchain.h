#pragma once
#include "rhi.h"
#include <volk.h>
#include <VkBootstrap.h>

#include <cstdint>
#include <vector>

namespace spark::rhi::vk {

class SwapChain final : public ISwapChain
{
public:
    SwapChain(const DeviceHandle& device, const SwapChainDesc& desc);
    ~SwapChain();

    bool Acquire(Frame& outFrame) override;
    bool Present(const Frame& frame) override;
    bool Resize(uint32_t width, uint32_t height) override;

    uint32_t GetImageCount() const override;
    uint32_t GetWidth() const;
    uint32_t GetHeight() const;

private:
    bool Build(uint32_t width, uint32_t height, VkSwapchainKHR oldSwapchain);
    void Release();

    DeviceHandle     m_device;
    VkDevice         m_vkDevice;
    VkPhysicalDevice m_physicalDevice;
    VkQueue          m_queue;
    VkSurfaceKHR     m_surface;
    uint32_t         m_queueFamilyIndex;

    vkb::Swapchain             m_swapchain;
    std::vector<VkImage>       m_images;
    std::vector<TextureHandle> m_textures;
    std::vector<TextureLayout> m_layouts;
    uint32_t                   m_width  = 0;
    uint32_t                   m_height = 0;
};

}  // namespace spark::rhi::vk
