#pragma once

#include "rhi.h"

#include <volk.h>

namespace spark::rhi::vk {

class Device final : public IDevice, public std::enable_shared_from_this<Device>
{
public:
    explicit Device(const ContextHandle& context);
    ~Device();

    CommandListHandle CreateCommandList(const QueueHandle& queue) override;
    SemaphoreHandle   CreateBinarySemaphore(const SemaphoreDesc& desc) override;
    FenceHandle       CreateFence(const FenceDesc& desc) override;
    SwapChainHandle   CreateSwapChain(const SwapChainDesc& desc) override;

    TextureHandle CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage,
                                               TextureLayout initialLayout) override;

    void Submit(const QueueHandle& queue, const QueueSubmitDesc& desc) override;
    void WaitIdle() override;

    IContext& GetContext() override;

    void* GetNativeObject() const override;

    ContextHandle GetContextHandle() const { return m_context; }
    DeviceHandle  GetSharedHandle()  { return shared_from_this(); }

    VkDevice    GetDevice() const { return m_device; }
    VkCommandPool GetCommandPool() const { return m_commandPool; }

private:
    ContextHandle m_context;
    VkDevice      m_device      = VK_NULL_HANDLE;
    VkCommandPool m_commandPool = VK_NULL_HANDLE;
};

DeviceHandle CreateDeviceVK(const ContextHandle& context);

}  // namespace spark::rhi::vk
