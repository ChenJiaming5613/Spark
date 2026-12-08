#pragma once

#include <memory>
#include <span>
#include <unordered_map>
#include <vector>
#include <volk.h>
#include "buffer.h"
#include "command_buffer.h"
#include "command_pool.h"
#include "context.h"
#include "descriptor_set.h"
#include "fence.h"
#include "image.h"
#include "render_pass.h"
#include "sampler.h"
#include "semaphore.h"
#include "utils/intrusive.h"

namespace spark::rhi {

class GraphicsPipeline;
struct GraphicsPipelineInfo;

class Device : public IntrusivePtrEnabled<Device, std::default_delete<Device>, MultiThreadCounter>
{
public:
    Device();

    Device(Device&&)            = delete;
    Device& operator=(Device&&) = delete;

    ~Device();

    [[nodiscard]] bool SetContext(const Context& context);

    VkDevice GetDevice() const { return m_device; }

    uint64_t GetFrameId() const { return m_frameId; }

    VkQueue GetPresentQueue() const;

    const QueueInfo& GetQueueInfo() const { return m_queueInfo; }

    bool NextFrameContext();

    SemaphoreHandle RequestSemaphore(VkSemaphoreTypeKHR semaphoreType);

    const ImageView& GetSwapchainImageView() const;

    RenderPassInfo GetSwapchainRenderPassInfo(SwapchainRenderPassType type) const;

    const GraphicsPipeline* RequestGraphicsPipeline(const RenderPassInfo& renderPassInfo, const GraphicsPipelineInfo& pipelineInfo);

    CommandBufferHandle RequestCommandBuffer(CommandBufferType commandBufferType = CommandBufferType::Generic) const;

    FenceHandle CreateFence();

    BufferHandle CreateBuffer(const BufferInfo& bufferInfo);

    [[nodiscard]] ImageHandle   CreateImage(const ImageInfo& info);
    [[nodiscard]] SamplerHandle CreateSampler(const SamplerInfo& info);

    [[nodiscard]] const DescriptorSetLayout* RequestDescriptorSetLayout(std::span<const VkDescriptorSetLayoutBinding> bindings);
    [[nodiscard]] const PipelineLayout* RequestPipelineLayout(std::span<const DescriptorSetLayout* const> setLayouts);
    [[nodiscard]] DescriptorSetHandle   AllocateDescriptorSet(const DescriptorSetLayout& layout);

    bool Submit(CommandBufferHandle& cmd, FenceHandle* fence = nullptr);

    void WaitIdle();

private:
    friend class WSI;
    friend class CommandBuffer;
    friend class FramebufferAllocator;

    enum class SwapchainFrameState : uint8_t
    {
        Idle,
        AcquirePending,
        GraphicsSubmitted,
        Presented,
    };

    struct FrameContext
    {
        FrameContext(Device* device, uint32_t frameContextIndex);
        ~FrameContext();
        FrameContext(const FrameContext&)            = delete;
        FrameContext& operator=(const FrameContext&) = delete;

        bool Begin();

        Device&  device;
        uint32_t frameContextIndex;

        std::array<CommandPool, QueueTypeCount> commandPools;
        FenceHandle                             fence;
        std::vector<FenceHandle>                earlyFences;
        std::vector<CommandBufferHandle>        pendingCommands;
        bool                                    pending = false;
        bool                                    ready   = false;
        SemaphoreHandle                         renderAcquireSemaphore;
        SemaphoreHandle                         renderFinishedSemaphore;
        uint32_t                                swapchainImageIndex = UINT32_MAX;
        const ImageView*                        swapchainImageView  = nullptr;
        SwapchainFrameState                     swapchainFrameState = SwapchainFrameState::Idle;
    };

    void InitFrameContexts(uint32_t frameContextCount);

    FrameContext& GetFrameContext() const;

    bool RegisterSwapchainImages(std::span<const VkImage> images, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage);
    void               UnregisterSwapchainImages();
    SemaphoreHandle    GetRenderAcquireSemaphore();
    void               SetSwapchainImageIndex(uint32_t index);
    void               SetRenderFinishedSemaphore(SemaphoreHandle renderFinishedSemaphore);
    bool               DrainPendingAcquire();
    bool               EnqueueCommandBuffer(CommandBufferHandle& cmd);
    bool               FlushGraphicsQueue(FenceHandle* completion);
    bool               FlushFrameSubmission();
    bool               HasSubmittedSwapchainWork() const;
    void               MarkSwapchainPresented() const;
    const RenderPass&  RequestRenderPass(const RenderPassInfo& renderPassInfo);
    const Framebuffer& RequestFramebuffer(const RenderPassInfo& renderPassInfo);

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    const Context*   m_context        = nullptr;
    QueueInfo        m_queueInfo;
    VmaAllocator_T*  m_allocator = nullptr;

    std::vector<std::unique_ptr<FrameContext>> m_frameContexts;
    uint32_t                                   m_frameContextIndex = 0;

    std::vector<ImageHandle> m_swapchainImages;
    // Render pass identity is hash-only (Granite style). A 64-bit hash collision
    // would reuse the wrong pass; add a full key comparison if that becomes a concern.
    std::unordered_map<utils::Hash, std::unique_ptr<RenderPass>> m_renderPasses;
    FramebufferAllocator                                         m_framebufferAllocator;
    uint64_t                                                     m_frameId = 0;

    VkDescriptorPool                                  m_descriptorPool = VK_NULL_HANDLE;
    std::vector<std::unique_ptr<DescriptorSetLayout>> m_descriptorSetLayouts;
    std::vector<std::unique_ptr<PipelineLayout>>      m_pipelineLayouts;
    // Graphics pipeline identity is hash-only (Granite style). A 64-bit hash
    // collision would reuse the wrong pipeline; this matches the Render Pass cache.
    std::unordered_map<utils::Hash, std::unique_ptr<GraphicsPipeline>> m_graphicsPipelines;
};

using DeviceHandle = IntrusivePtr<Device>;

}  // namespace spark::rhi
