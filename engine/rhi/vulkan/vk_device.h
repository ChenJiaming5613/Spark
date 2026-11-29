#pragma once

#include "rhi.h"

#include "vk_commandlist.h"
#include "vk_fence.h"
#include "vk_semaphore.h"
#include "vk_swapchain.h"
#include "vk_texture.h"

#include <volk.h>

#include <vector>

namespace spark::rhi::vk {

struct PendingSubmission
{
    std::vector<CommandListHandle> commandLists;
    std::vector<SemaphoreHandle>   waitSemaphores;
    std::vector<SemaphoreHandle>   signalSemaphores;
    FenceHandle                    signalFence;
    uint64_t                       submissionId = 0;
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

    IContext& GetContext() override;

    void* GetNativeDevice() const override;

    VkDevice      GetDevice() const { return m_device; }
    VkCommandPool GetCommandPool() const { return m_commandPool; }

private:
    void ClearSubmissions();

    IContext&     m_context;
    VkDevice      m_device      = VK_NULL_HANDLE;
    VkCommandPool m_commandPool = VK_NULL_HANDLE;

    std::vector<PendingSubmission> m_pendingSubmissions;
    uint64_t                       m_nextSubmissionId = 1;
};

DeviceHandle CreateDeviceVK(IContext& context);

}  // namespace spark::rhi::vk
