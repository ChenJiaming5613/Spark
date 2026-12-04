#pragma once

#include <memory>
#include <span>
#include <vector>
#include <volk.h>
#include "utils/intrusive.h"
#include "context.h"
#include "command_pool.h"
#include "command_buffer.h"
#include "image.h"
#include "semaphore.h"

namespace spark::rhi {

class Device : public IntrusivePtrEnabled<Device, std::default_delete<Device>, MultiThreadCounter>
{
public:
    Device() = default;

    Device(Device&&)            = delete;
    Device& operator=(Device&&) = delete;

    ~Device() = default;

    void SetContext(const Context& context);

    VkDevice GetDevice() const { return m_device; }

    const QueueInfo& GetQueueInfo() const { return m_queueInfo; }

    void InitFrameContexts(uint32_t frameContextCount);

    void NextFrameContext();

    SemaphoreHandle RequestSemaphore(VkSemaphoreTypeKHR semaphoreType);

    const ImageView& GetSwapchainView() const;
    RenderPassInfo   GetSwapchainRenderPass(SwapchainRenderPassType type) const;

    CommandBufferHandle RequestCommandBuffer(CommandBufferType commandBufferType = CommandBufferType::Generic);

    bool Submit(CommandBufferHandle& cmd);

private:
    friend class WSI;
    friend class CommandBuffer;
    bool InitSwapchain(std::span<const VkImage> images, VkExtent2D extent, VkFormat format, VkSurfaceTransformFlagBitsKHR transform, VkImageUsageFlags usage);
    void            DeinitSwapchain();
    void            SetSwapchainSync(uint32_t imageIndex, SemaphoreHandle acquire, SemaphoreHandle presentWait);
    SemaphoreHandle ConsumeReleaseSemaphore();
    VkRenderPass    RequestRenderPass(const RenderPassInfo& info);
    VkFramebuffer   RequestFramebuffer(VkRenderPass renderPass, const RenderPassInfo& info);

    struct CachedFramebuffer
    {
        VkRenderPass   renderPass;
        VkImageView    attachment;
        VkExtent2D     extent;
        VkFramebuffer framebuffer;
    };

    std::vector<ImageHandle>       m_swapchainImages;
    std::vector<CachedFramebuffer> m_framebuffers;
    VkRenderPass                   m_swapchainRenderPass = VK_NULL_HANDLE;
    uint32_t                       m_swapchainImageIndex = UINT32_MAX;
    SemaphoreHandle                m_acquireSemaphore;
    SemaphoreHandle                m_presentWaitSemaphore;
    SemaphoreHandle                m_releaseSemaphore;
    uint64_t                       m_frameSerial = 0;

    struct FrameContext
    {
        FrameContext(Device* device, uint32_t frameContextIndex);
        ~FrameContext();
        FrameContext(const FrameContext&)            = delete;
        FrameContext& operator=(const FrameContext&) = delete;

        bool Begin();

        Device&  device;
        uint32_t frameContextIndex;

        std::array<std::vector<CommandPool>, QueueTypeCount> commandPools;
        VkFence                                              fence   = VK_NULL_HANDLE;
        bool                                                 pending = false;
        SemaphoreHandle                                      waitedAcquire;
    };

    FrameContext& GetFrameContext() const;

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    const Context*   m_context        = nullptr;
    QueueInfo        m_queueInfo;

    bool                                       m_frameReady  = false;
    uint32_t                                   m_threadCount = 1;
    std::vector<std::unique_ptr<FrameContext>> m_frameContexts;
    uint32_t                                   m_frameContextIndex = 0;
};

using DeviceHandle = IntrusivePtr<Device>;

}  // namespace spark::rhi
