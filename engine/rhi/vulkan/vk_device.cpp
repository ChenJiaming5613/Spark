#include "vk_device.h"
#include "vk_commandlist.h"
#include "vk_common.h"
#include "vk_fence.h"
#include "vk_swapchain.h"
#include "vk_texture.h"

namespace spark::rhi::vk {

Device::Device(VkDevice device, VkPhysicalDevice physicalDevice, VkQueue queue, uint32_t queueFamilyIndex)
    : m_device(device)
    , m_physicalDevice(physicalDevice)
    , m_queue(queue)
    , m_queueFamilyIndex(queueFamilyIndex)
    , m_commandPool(VK_NULL_HANDLE)
    , m_submitFence(VK_NULL_HANDLE)
    , m_fenceValue(0)
{
    const VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                              VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, m_queueFamilyIndex};
    VK_CHECK(vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_commandPool));

    const VkFenceCreateInfo fenceInfo = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, 0};
    VK_CHECK(vkCreateFence(m_device, &fenceInfo, nullptr, &m_submitFence));
}

Device::~Device()
{
    if(m_submitFence != VK_NULL_HANDLE)
    {
        vkDestroyFence(m_device, m_submitFence, nullptr);
    }
    if(m_commandPool != VK_NULL_HANDLE)
    {
        vkDestroyCommandPool(m_device, m_commandPool, nullptr);
    }
}

CommandListHandle Device::CreateCommandList()
{
    const VkCommandBufferAllocateInfo allocInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
                                                   m_commandPool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(m_device, &allocInfo, &commandBuffer));

    return MakeRefCount<CommandList>(GetSharedHandle(), commandBuffer);
}

FenceHandle Device::CreateFence()
{
    return MakeRefCount<Fence>(GetSharedHandle());
}

SwapChainHandle Device::CreateSwapChain(const SwapChainDesc& desc)
{
    return MakeRefCount<SwapChain>(GetSharedHandle(), desc);
}

TextureHandle Device::CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage, TextureLayout initialLayout)
{
    return MakeRefCount<Texture>(GetSharedHandle(), desc, reinterpret_cast<VkImage>(nativeImage), initialLayout);
}

uint64_t Device::Submit(const CommandListHandle& commandList)
{
    const VkCommandBuffer commandBuffer = static_cast<CommandList*>(commandList.get())->GetCommandBuffer();

    VK_CHECK(vkResetFences(m_device, 1, &m_submitFence));

    const VkSubmitInfo submitInfo = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &commandBuffer, 0, nullptr};
    VK_CHECK(vkQueueSubmit(m_queue, 1, &submitInfo, m_submitFence));

    ++m_fenceValue;
    return m_fenceValue;
}

void Device::WaitForFence(const FenceHandle& fence, uint64_t value)
{
    (void)fence;

    if(value == 0 || value > m_fenceValue)
    {
        return;
    }

    const VkResult waitResult = vkWaitForFences(m_device, 1, &m_submitFence, VK_TRUE, 10000000000ULL);
    if(waitResult != VK_SUCCESS && waitResult != VK_TIMEOUT)
    {
        VK_CHECK(waitResult);
    }
}

void Device::WaitForIdle()
{
    VK_CHECK(vkDeviceWaitIdle(m_device));
}

void* Device::GetNativeObject() const
{
    return static_cast<void*>(m_device);
}

DeviceHandle CreateDevice(const DeviceDesc& desc)
{
    return MakeRefCount<Device>(static_cast<VkDevice>(desc.nativeDevice), static_cast<VkPhysicalDevice>(desc.nativePhysicalDevice),
                                static_cast<VkQueue>(desc.nativeQueue), desc.queueFamilyIndex);
}

}  // namespace spark::rhi::vk
