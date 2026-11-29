#pragma once

#include "rhi.h"

#include "vk_commandlist.h"
#include "vk_fence.h"
#include "vk_semaphore.h"
#include "vk_swapchain.h"
#include "vk_texture.h"

#include <volk.h>

#include <cstddef>
#include <unordered_map>
#include <vector>

namespace spark::rhi::vk {

struct PendingSubmission
{
    std::vector<CommandListHandle> commandLists;
    std::vector<SemaphoreHandle>   waitSemaphores;
    std::vector<SemaphoreHandle>   signalSemaphores;
    FenceHandle                    signalFence;
    IQueue*                        queue        = nullptr;
    uint64_t                       submissionId = 0;
};

struct FrameContext
{
    std::vector<CommandListHandle> commandLists;
    std::vector<CommandListHandle> pendingCommandLists;
    size_t                         usedCommandListCount = 0;
    SemaphoreHandle                acquireSemaphore;
    SemaphoreHandle                releaseSemaphore;
    FenceHandle                    frameFence;
};

class Device final : public RefCounter<IDevice>
{
public:
    explicit Device(IContext& context);
    ~Device() override;

    CommandListHandle CreateCommandList(IQueue& queue) override;
    SemaphoreHandle   CreateBinarySemaphore(const SemaphoreDesc& desc) override;
    FenceHandle       CreateFence(const FenceDesc& desc) override;
    SwapChainHandle   CreateSwapChain(const SwapChainDesc& desc) override;

    TextureHandle CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage, TextureLayout initialLayout) override;

    void Submit(IQueue& queue, QueueSubmitDesc&& desc) override;
    void RetireSubmissions() override;
    void WaitIdle() override;

    void BeginFrame(uint32_t frameIndex, SemaphoreHandle acquireSemaphore, SemaphoreHandle releaseSemaphore, FenceHandle frameFence) override;
    CommandListHandle RequestCommandList() override;
    void              Submit(CommandListHandle& cmd) override;
    void              EndFrame() override;

    IContext& GetContext() override;

    void* GetNativeDevice() const override;

    VkDevice      GetDevice() const { return m_device; }
    VkCommandPool GetCommandPool() const { return m_commandPool; }

private:
    void ClearSubmissions();

    IContext&     m_context;
    IQueue&       m_graphicsQueue;
    VkDevice      m_device      = VK_NULL_HANDLE;
    VkCommandPool m_commandPool = VK_NULL_HANDLE;

    std::vector<PendingSubmission>        m_pendingSubmissions;
    std::unordered_map<IQueue*, uint64_t> m_completedSubmissionIds;
    std::vector<FrameContext>             m_frameContexts;
    uint32_t                              m_currentFrameIndex = 0;
    bool                                  m_frameActive       = false;
    uint64_t                              m_nextSubmissionId  = 1;
};

DeviceHandle CreateDeviceVK(IContext& context);

}  // namespace spark::rhi::vk
