#pragma once

#include <cstddef>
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
#include "shader_reflection.h"
#include "base/intrusive.h"

namespace spark::rhi {

class DescriptorSetAllocator;
class GraphicsPipeline;
struct GraphicsPipelineDesc;
using GraphicsPipelineHandle = IntrusivePtr<GraphicsPipeline>;

struct CapturedFrame
{
    uint32_t               width    = 0;
    uint32_t               height   = 0;
    VkFormat               format   = VK_FORMAT_UNDEFINED;
    uint32_t               rowPitch = 0;
    std::vector<std::byte> bytes;
};

class Device : public IntrusivePtrEnabled<Device, std::default_delete<Device>, MultiThreadCounter>
{
public:
    Device();

    Device(Device&&)            = delete;
    Device& operator=(Device&&) = delete;

    // External resource Handles must be released before the Device is destroyed.
    // The destructor waits for GPU work to finish, but does not extend Handle lifetimes.
    ~Device();

    // Binds a Context exactly once. Rebinding after success is rejected without
    // changing existing state; a failed first attempt leaves the Device retryable.
    bool SetContext(const Context& context);

    VkDevice GetDevice() const { return m_device; }

    uint32_t GetFrameContextIndex() const { return m_frameContextIndex; }
    uint64_t GetFrameId() const { return m_frameId; }

    [[nodiscard]] VkDeviceSize GetMinStorageBufferOffsetAlignment() const;
    uint32_t                   GetFrameContextCount() const { return static_cast<uint32_t>(m_frameContexts.size()); }

    VkQueue GetPresentQueue() const;

    const QueueInfo& GetQueueInfo() const { return m_queueInfo; }

    bool NextFrameContext();

    bool InitOffscreenBackbuffer(VkExtent2D extent, VkFormat format, uint32_t imageCount);
    void ShutdownOffscreenBackbuffer();
    bool BeginOffscreenFrame();
    bool EndOffscreenFrame(CapturedFrame* capture = nullptr);

    const ImageView& GetBackbufferImageView() const;

    RenderPassInfo GetBackbufferRenderPassInfo(BackbufferRenderPassType type);

    GraphicsPipelineHandle RequestGraphicsPipeline(const RenderPassInfo& renderPassInfo, const GraphicsPipelineDesc& pipelineDesc);
    // Returns the render pass handle matching renderPassInfo. Used by external renderers that build pipelines from
    // raw Vulkan handles (e.g. ImGui_ImplVulkan). The render pass stays owned and cached by this Device.
    [[nodiscard]] VkRenderPass GetRenderPass(const RenderPassInfo& renderPassInfo);
    const DescriptorSetLayout* RequestDescriptorSetLayout(std::span<const VkDescriptorSetLayoutBinding> bindings);
    const PipelineLayout*      RequestPipelineLayout(std::span<const DescriptorSetLayout* const> setLayouts,
                                                     std::span<const VkPushConstantRange>        pushConstantRanges = {});
    [[nodiscard]] const PipelineLayout* RequestPipelineLayoutFromShaders(std::span<const ShaderStageInfo> stages,
                                                                         std::span<const DescriptorBindingOverride> bindingOverrides = {});
    [[nodiscard]] const PipelineLayout* RequestPipelineLayoutFromReflection(const ShaderReflection& reflection,
                                                                            std::span<const DescriptorBindingOverride> bindingOverrides = {});
    [[nodiscard]] const Sampler* RequestSampler(const SamplerCreateInfo& samplerCreateInfo);
    [[nodiscard]] bool           SupportsLinearBlit(VkFormat format) const;
    [[nodiscard]] bool           SupportsSampledImageFormat(VkFormat format) const;

    CommandBufferHandle AllocateCommandBuffer(CommandBufferType commandBufferType = CommandBufferType::Generic) const;
    // Serialize allocation and final handle release on this Device. Keep the set
    // and its resources alive through the last recorded or submitted GPU use.
    DescriptorSetHandle AllocateDescriptorSet(const DescriptorSetLayout& layout);

    BufferHandle    CreateBuffer(const BufferCreateInfo& bufferCreateInfo);
    ImageHandle     CreateImage(const ImageCreateInfo& imageCreateInfo);
    SemaphoreHandle CreateSemaphore(const SemaphoreCreateInfo& semaphoreCreateInfo);
    FenceHandle     CreateFence();

    // A successful enqueue moves cmd into the pending batch. If a completion fence
    // was requested and flushing fails, this may return false after cmd was moved.
    bool Submit(CommandBufferHandle& cmd, FenceHandle* fence = nullptr);

    void WaitIdle() const;

    // Collects completed GPU timestamps and resets queries on cmd.
    // Precondition: cmd is recording and outside any active render pass.
    void CollectGpuProfiler(CommandBuffer& cmd);

    uint64_t AllocateImageViewId();

private:
    friend class CommandBuffer;
    friend class DescriptorSet;
    friend class FramebufferAllocator;
    friend class GpuZoneScope;
    friend class WSI;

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
        bool IsValid() const;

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
        const ImageView*                        backbufferView      = nullptr;
        bool                                    frameStarted        = false;
    };

    bool InitFrameContexts(uint32_t frameContextCount);

    bool ValidateBufferDescriptorRange(VkDescriptorType type, VkDeviceSize bufferSize, VkDeviceSize offset, VkDeviceSize& inOutRange) const;

    void             SelectDefaultDepthImageFormat();
    const ImageView* GetOrCreateDefaultDepthAttachment(VkExtent2D extent);

    FrameContext& GetFrameContext() const;

    bool RegisterSwapchainImages(std::span<const VkImage> images, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageLayout swapchainLayout);
    void                       UnregisterSwapchainImages();
    SemaphoreHandle            GetRenderAcquireSemaphore();
    void                       SetSwapchainImageIndex(uint32_t index);
    void                       SetOffscreenBackbufferView(const ImageView& view);
    void                       SetRenderFinishedSemaphore(SemaphoreHandle renderFinishedSemaphore);
    bool                       DrainPendingAcquire();
    bool                       EnqueueCommandBuffer(CommandBufferHandle& cmd);
    bool                       FlushGraphicsQueue(FenceHandle* completion);
    bool                       FlushFrameSubmission();
    bool                       HasSubmittedSwapchainWork() const;
    void                       MarkSwapchainPresented() const;
    const RenderPass&          RequestRenderPass(const RenderPassInfo& renderPassInfo);
    const Framebuffer&         RequestFramebuffer(const RenderPassInfo& renderPassInfo);
    const DescriptorSetLayout* RequestEmptyDescriptorSetLayout();
    void                       InitGpuProfiler();
    void                       ShutdownGpuProfiler();
    [[nodiscard]] void*        GetGpuProfilerContext() const { return m_gpuProfilerCtx; }

    VkInstance       m_instance       = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice         m_device         = VK_NULL_HANDLE;
    const Context*   m_context        = nullptr;
    QueueInfo        m_queueInfo;
    VmaAllocator_T*  m_allocator      = nullptr;
    void*            m_gpuProfilerCtx = nullptr;

    std::vector<std::unique_ptr<FrameContext>> m_frameContexts;
    uint32_t                                   m_frameContextIndex = 0;

    std::vector<ImageHandle> m_swapchainImages;
    uint64_t                 m_swapchainImageGeneration = 0;
    std::vector<ImageHandle> m_offscreenBackbufferImages;
    std::vector<bool>        m_offscreenBackbufferInitialized;
    VkFormat                 m_offscreenBackbufferFormat = VK_FORMAT_UNDEFINED;
    VkFormat                 m_defaultDepthImageFormat   = VK_FORMAT_UNDEFINED;
    ImageHandle              m_defaultDepthImage;
    uint64_t                 m_defaultDepthImageGeneration = 0;
    VkExtent2D               m_defaultDepthImageExtent     = {};
    // Render pass identity is hash-only (Granite style). A 64-bit hash collision
    // would reuse the wrong pass; add a full key comparison if that becomes a concern.
    std::unordered_map<Hash, std::unique_ptr<RenderPass>> m_renderPasses;
    FramebufferAllocator                                  m_framebufferAllocator;
    uint64_t                                              m_frameId         = 0;
    uint64_t                                              m_nextImageViewId = 1;

    std::vector<std::unique_ptr<DescriptorSetLayout>>                                       m_descriptorSetLayouts;
    std::unordered_map<const DescriptorSetLayout*, std::unique_ptr<DescriptorSetAllocator>> m_descriptorSetAllocators;
    std::vector<std::unique_ptr<PipelineLayout>>                                            m_pipelineLayouts;
    std::vector<std::unique_ptr<Sampler>>                                                   m_samplers;
    // Hash buckets narrow candidates; every entry is then checked against its full
    // creation description so equal hashes can hold distinct pipelines.
    std::unordered_map<Hash, std::vector<GraphicsPipelineHandle>> m_graphicsPipelines;
};

using DeviceHandle = IntrusivePtr<Device>;

}  // namespace spark::rhi
