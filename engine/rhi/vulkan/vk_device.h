#pragma once
#include "rhi.h"
#include <volk.h>

namespace spark::rhi::vk {

class Device final : public IDevice, public std::enable_shared_from_this<Device>
{
public:
    Device(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue queue, uint32_t queueFamilyIndex);
    ~Device();

    CommandListHandle CreateCommandList() override;
    FenceHandle       CreateFence() override;
    SwapChainHandle   CreateSwapChain(const SwapChainDesc& desc) override;

    TextureHandle CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage, TextureLayout initialLayout) override;

    uint64_t Submit(const CommandListHandle& commandList) override;
    void     WaitForFence(const FenceHandle& fence, uint64_t value) override;
    void     WaitForIdle() override;

    void* GetNativeObject() const override;

    VkDevice         GetDevice() const { return m_device; }
    VkPhysicalDevice GetPhysicalDevice() const { return m_physicalDevice; }
    VkQueue          GetQueue() const { return m_queue; }
    uint32_t         GetQueueFamilyIndex() const { return m_queueFamilyIndex; }
    VkCommandPool    GetCommandPool() const { return m_commandPool; }
    uint64_t         GetFenceValue() const { return m_fenceValue; }

    DeviceHandle GetSharedHandle() { return shared_from_this(); }

private:
    VkDevice         m_device;
    VkPhysicalDevice m_physicalDevice;
    VkQueue          m_queue;
    uint32_t         m_queueFamilyIndex;
    VkCommandPool    m_commandPool;
    VkFence          m_submitFence;
    uint64_t         m_fenceValue;
};

DeviceHandle CreateDevice(const DeviceDesc& desc);

}  // namespace spark::rhi::vk
