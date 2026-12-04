#pragma once

#include <string>
#include <vector>
#include <volk.h>
#include "context.h"
#include "device.h"
#include "semaphore.h"

namespace spark::rhi {

struct SurfaceInfo
{
    VkSurfaceCapabilitiesKHR        surfaceCapabilities;
    std::vector<VkSurfaceFormatKHR> surfaceFormats;
    std::vector<VkPresentModeKHR>   presentModes;
};

class WSIPlatform
{
public:
    virtual ~WSIPlatform() = default;

    virtual bool Init(const std::string& title, uint32_t width, uint32_t height) = 0;

    virtual bool PollEvents() = 0;

    virtual VkSurfaceKHR CreateSurface(VkInstance instance) = 0;

    virtual void DestroySurface(VkInstance instance, VkSurfaceKHR surface);

    virtual std::vector<const char*> GetInstanceExtensions() = 0;

    virtual std::vector<const char*> GetDeviceExtensions() { return {VK_KHR_SWAPCHAIN_EXTENSION_NAME}; }

    virtual VkFormat GetPreferredSwapchainFormat() { return VK_FORMAT_B8G8R8A8_SRGB; }

    virtual uint32_t GetSurfaceWidth() = 0;

    virtual uint32_t GetSurfaceHeight() = 0;

    virtual bool ShouldResize() const { return false; }

    virtual void NotifyCurrentSwapchainDimensions(uint32_t width, uint32_t height)
    {
        (void)width;
        (void)height;
    }
};

class WSI
{
public:
    WSI() = default;

    ~WSI();

    void SetWSIPlatform(WSIPlatform* wsiPlatform) { m_wsiPlatform = wsiPlatform; }

    bool Init();

    WSIPlatform& GetWSIPlatform() const { return *m_wsiPlatform; }

    Context& GetContext() { return *m_context; }

    Device& GetDevice() { return *m_device; }

    bool BeginFrame();

    bool EndFrame();

private:
    bool InitContext();

    bool InitDevice();

    bool InitSwapchain();
    void DestroySwapchain();
    bool RebuildSwapchain();
    void WaitSwapchainIdle();

    WSIPlatform*                 m_wsiPlatform = nullptr;
    ContextHandle                m_context;
    DeviceHandle                 m_device;
    VkSurfaceKHR                 m_surface   = VK_NULL_HANDLE;
    VkSwapchainKHR               m_swapchain = VK_NULL_HANDLE;
    std::vector<VkImage>         m_swapchainImages;
    std::vector<SemaphoreHandle> m_releaseSemaphores;
    uint32_t                     m_swapchainImageIndex = UINT32_MAX;
    VkExtent2D                   m_swapchainExtent{};
    bool                         m_swapchainDirty = false;
};

}  // namespace spark::rhi
