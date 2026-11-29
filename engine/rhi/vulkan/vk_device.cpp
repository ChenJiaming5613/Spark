#include "vk_device.h"
#include "vk_common.h"
#include "vk_conversion.h"
#include "vk_context.h"
#include "vk_queue.h"

#include <utility>

namespace spark::rhi::vk {

Device::Device(IContext& context)
    : m_context(context)
    , m_device(static_cast<Context&>(context).GetVkDevice())
{
    const Queue&   queue       = static_cast<const Queue&>(context.GetQueue(QueueType::Graphics));
    const uint32_t familyIndex = queue.GetFamilyIndex();

    const VkCommandPoolCreateInfo poolInfo = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
                                              VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, familyIndex};
    VK_CHECK(vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_commandPool));
}

Device::~Device()
{
    ClearSubmissions();

    if(m_commandPool != VK_NULL_HANDLE)
    {
        vkDestroyCommandPool(m_device, m_commandPool, nullptr);
    }
}

CommandListHandle Device::CreateCommandList(IQueue& queue)
{
    (void)queue;

    const VkCommandBufferAllocateInfo allocInfo = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
                                                   m_commandPool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};

    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(m_device, &allocInfo, &commandBuffer));

    return CommandListHandle::Create(new CommandList(*this, commandBuffer));
}

SemaphoreHandle Device::CreateBinarySemaphore(const SemaphoreDesc& desc)
{
    return SemaphoreHandle::Create(new Semaphore(*this, desc));
}

FenceHandle Device::CreateFence(const FenceDesc& desc)
{
    return FenceHandle::Create(new Fence(*this, desc));
}

SwapChainHandle Device::CreateSwapChain(const SwapChainDesc& desc)
{
    return SwapChainHandle::Create(new SwapChain(*this, desc));
}

TextureHandle Device::CreateTextureFromNativeImage(const TextureDesc& desc, void* nativeImage, TextureLayout initialLayout)
{
    return TextureHandle::Create(new Texture(desc, reinterpret_cast<VkImage>(nativeImage), initialLayout));
}

void Device::Submit(IQueue& queue, QueueSubmitDesc&& desc)
{
    std::vector<VkSemaphore>          waitSemaphores;
    std::vector<VkPipelineStageFlags> waitStages;
    std::vector<VkSemaphore>          signalSemaphores;
    std::vector<VkCommandBuffer>      commandBuffers;

    waitSemaphores.reserve(desc.waitSemaphores.size());
    waitStages.reserve(desc.waitSemaphores.size());
    for(auto& wait : desc.waitSemaphores)
    {
        if(!wait.semaphore)
        {
            continue;
        }
        VkSemaphore semaphore = static_cast<Semaphore*>(wait.semaphore.Get())->GetSemaphore();
        if(semaphore == VK_NULL_HANDLE)
        {
            continue;
        }
        waitSemaphores.push_back(semaphore);
        waitStages.push_back(ToVkStageFlags(wait.stages));
    }

    commandBuffers.reserve(desc.commandLists.size());
    for(auto& commandList : desc.commandLists)
    {
        if(commandList)
        {
            commandBuffers.push_back(static_cast<CommandList*>(commandList.Get())->GetCommandBuffer());
        }
    }

    signalSemaphores.reserve(desc.signalSemaphores.size());
    for(auto& signal : desc.signalSemaphores)
    {
        if(!signal.semaphore)
        {
            continue;
        }
        VkSemaphore semaphore = static_cast<Semaphore*>(signal.semaphore.Get())->GetSemaphore();
        if(semaphore != VK_NULL_HANDLE)
        {
            signalSemaphores.push_back(semaphore);
        }
    }

    VkFence submitFence = VK_NULL_HANDLE;
    if(desc.signalFence)
    {
        submitFence = static_cast<Fence*>(desc.signalFence.Get())->GetFence();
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

    if(submitFence != VK_NULL_HANDLE)
    {
        VK_CHECK(vkResetFences(m_device, 1, &submitFence));
    }

    PendingSubmission pending;
    pending.submissionId = m_nextSubmissionId++;
    pending.commandLists = std::move(desc.commandLists);
    pending.signalFence  = std::move(desc.signalFence);

    for(auto& wait : desc.waitSemaphores)
    {
        pending.waitSemaphores.push_back(std::move(wait.semaphore));
    }
    for(auto& signal : desc.signalSemaphores)
    {
        pending.signalSemaphores.push_back(std::move(signal.semaphore));
    }

    VK_CHECK(vkQueueSubmit(static_cast<Queue&>(queue).GetQueue(), 1, &submitInfo, submitFence));
    m_pendingSubmissions.push_back(std::move(pending));
}

void Device::RetireSubmissions()
{
    for(auto it = m_pendingSubmissions.begin(); it != m_pendingSubmissions.end();)
    {
        const bool complete = !it->signalFence || it->signalFence->GetCompletedValue() != 0;
        if(complete)
        {
            it = m_pendingSubmissions.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void Device::WaitIdle()
{
    VK_CHECK(vkDeviceWaitIdle(m_device));
    m_pendingSubmissions.clear();
}

IContext& Device::GetContext()
{
    return m_context;
}

void* Device::GetNativeDevice() const
{
    return static_cast<void*>(m_device);
}

void Device::ClearSubmissions()
{
    m_pendingSubmissions.clear();
}

DeviceHandle CreateDeviceVK(IContext& context)
{
    if(context.GetGraphicsAPI() != GraphicsAPI::Vulkan)
    {
        return {};
    }

    return DeviceHandle::Create(new Device(context));
}

}  // namespace spark::rhi::vk
