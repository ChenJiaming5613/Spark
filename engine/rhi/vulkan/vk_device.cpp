#include "vk_device.h"
#include "vk_commandlist.h"
#include "vk_common.h"
#include "vk_conversion.h"
#include "vk_context.h"
#include "vk_fence.h"
#include "vk_queue.h"
#include "vk_semaphore.h"
#include "vk_swapchain.h"
#include "vk_texture.h"

#include <vector>

namespace spark::rhi::vk {

Device::Device(const ContextHandle& context)
    : m_context(context)
    , m_device(static_cast<Context*>(context.get())->GetVkDevice())
{
    const auto     queue       = context->GetQueue(QueueType::Graphics);
    const auto*    vkQueue     = static_cast<Queue*>(queue.get());
    const uint32_t familyIndex = vkQueue ? vkQueue->GetFamilyIndex() : 0;

    const VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                              VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, familyIndex};
    VK_CHECK(vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_commandPool));
}

Device::~Device()
{
    if(m_commandPool != VK_NULL_HANDLE)
    {
        vkDestroyCommandPool(m_device, m_commandPool, nullptr);
    }
}

CommandListHandle Device::CreateCommandList(const QueueHandle& queue)
{
    if(!queue)
    {
        SPARK_LOG_ERROR("[VulkanDevice] CreateCommandList requires a queue");
        return nullptr;
    }

    const VkCommandBufferAllocateInfo allocInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
                                                   m_commandPool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(m_device, &allocInfo, &commandBuffer));

    return MakeRefCount<CommandList>(GetSharedHandle(), commandBuffer);
}

SemaphoreHandle Device::CreateBinarySemaphore(const SemaphoreDesc& desc)
{
    return MakeRefCount<Semaphore>(GetSharedHandle(), desc);
}

FenceHandle Device::CreateFence(const FenceDesc& desc)
{
    return MakeRefCount<Fence>(GetSharedHandle(), desc);
}

SwapChainHandle Device::CreateSwapChain(const SwapChainDesc& desc)
{
    return MakeRefCount<SwapChain>(GetSharedHandle(), desc);
}

TextureHandle Device::CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage, TextureLayout initialLayout)
{
    return MakeRefCount<Texture>(GetSharedHandle(), desc, reinterpret_cast<VkImage>(nativeImage), initialLayout);
}

void Device::Submit(const QueueHandle& queue, const QueueSubmitDesc& desc)
{
    if(!queue)
    {
        SPARK_LOG_ERROR("[VulkanDevice] Submit requires a queue");
        return;
    }

    std::vector<VkSemaphore>          waitSemaphores;
    std::vector<VkPipelineStageFlags> waitStages;
    waitSemaphores.reserve(desc.waitSemaphores.size());
    waitStages.reserve(desc.waitSemaphores.size());
    for(const auto& wait : desc.waitSemaphores)
    {
        if(!wait.semaphore)
        {
            continue;
        }
        VkSemaphore semaphore = static_cast<Semaphore*>(wait.semaphore.get())->GetSemaphore();
        if(semaphore == VK_NULL_HANDLE)
        {
            continue;
        }
        waitSemaphores.push_back(semaphore);
        waitStages.push_back(ToVkStageFlags(wait.stages));
    }

    std::vector<VkCommandBuffer> commandBuffers;
    commandBuffers.reserve(desc.commandLists.size());
    for(const auto& commandList : desc.commandLists)
    {
        if(commandList)
        {
            commandBuffers.push_back(static_cast<CommandList*>(commandList.get())->GetCommandBuffer());
        }
    }

    std::vector<VkSemaphore> signalSemaphores;
    signalSemaphores.reserve(desc.signalSemaphores.size());
    for(const auto& signal : desc.signalSemaphores)
    {
        if(!signal.semaphore)
        {
            continue;
        }
        VkSemaphore semaphore = static_cast<Semaphore*>(signal.semaphore.get())->GetSemaphore();
        if(semaphore != VK_NULL_HANDLE)
        {
            signalSemaphores.push_back(semaphore);
        }
    }

    VkFence submitFence = VK_NULL_HANDLE;
    if(desc.signalFence)
    {
        submitFence = static_cast<Fence*>(desc.signalFence.get())->GetFence();
    }

    const VkSubmitInfo submitInfo = {VK_STRUCTURE_TYPE_SUBMIT_INFO,
                                     nullptr,
                                     static_cast<uint32_t>(waitSemaphores.size()),
                                     waitSemaphores.empty() ? nullptr : waitSemaphores.data(),
                                     waitStages.empty() ? nullptr : waitStages.data(),
                                     static_cast<uint32_t>(commandBuffers.size()),
                                     commandBuffers.empty() ? nullptr : commandBuffers.data(),
                                     static_cast<uint32_t>(signalSemaphores.size()),
                                     signalSemaphores.empty() ? nullptr : signalSemaphores.data()};

    const VkQueue vkQueue = static_cast<Queue*>(queue.get())->GetQueue();
    if(submitFence != VK_NULL_HANDLE)
    {
        VK_CHECK(vkResetFences(m_device, 1, &submitFence));
    }
    VK_CHECK(vkQueueSubmit(vkQueue, 1, &submitInfo, submitFence));
}

void Device::WaitIdle()
{
    VK_CHECK(vkDeviceWaitIdle(m_device));
}

IContext& Device::GetContext()
{
    return *m_context;
}

void* Device::GetNativeObject() const
{
    return static_cast<void*>(m_device);
}

DeviceHandle CreateDeviceVK(const ContextHandle& context)
{
    if(!context || context->GetGraphicsAPI() != GraphicsAPI::Vulkan)
    {
        return nullptr;
    }
    return MakeRefCount<Device>(context);
}

}  // namespace spark::rhi::vk
