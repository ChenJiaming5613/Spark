#pragma once

#include <memory>
#include <span>
#include <unordered_map>
#include <vector>
#include <volk.h>
#include "utils/intrusive.h"
#include "context.h"
#include "command_pool.h"
#include "command_buffer.h"
#include "image.h"
#include "render_pass.h"
#include "semaphore.h"

namespace spark::rhi {

class Device : public IntrusivePtrEnabled<Device, std::default_delete<Device>, MultiThreadCounter>
{
public:
    Device();

    Device(Device&&)            = delete;
    Device& operator=(Device&&) = delete;

    ~Device();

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
    friend class FramebufferAllocator;
    bool InitSwapchain(std::span<const VkImage> images, VkExtent2D extent, VkFormat format, VkSurfaceTransformFlagBitsKHR transform, VkImageUsageFlags usage);
    void               CleanupSwapchain();
    void               SetSwapchainSync(uint32_t imageIndex, SemaphoreHandle acquire, SemaphoreHandle presentWait);
    SemaphoreHandle    ConsumeReleaseSemaphore();
    const RenderPass&  RequestRenderPass(const RenderPassInfo& renderPassInfo);
    const Framebuffer& RequestFramebuffer(const RenderPassInfo& renderPassInfo);

    std::vector<ImageHandle> m_swapchainImages;
    // Render pass identity is hash-only (Granite style). A 64-bit hash collision
    // would reuse the wrong pass; add a full key comparison if that becomes a concern.
    std::unordered_map<utils::Hash, std::unique_ptr<RenderPass>> m_renderPasses;
    FramebufferAllocator                                         m_framebufferAllocator;
    uint32_t                                                     m_swapchainImageIndex = UINT32_MAX;
    SemaphoreHandle                                              m_acquireSemaphore;
    SemaphoreHandle                                              m_presentWaitSemaphore;
    SemaphoreHandle                                              m_releaseSemaphore;
    uint64_t                                                     m_frameSerial = 0;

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
