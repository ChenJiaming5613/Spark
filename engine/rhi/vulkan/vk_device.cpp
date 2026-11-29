#include "vk_device.h"
#include "vk_common.h"
#include "vk_conversion.h"
#include "vk_context.h"
#include "vk_queue.h"

#include <utils/log.h>

#include <algorithm>
#include <utility>

namespace spark::rhi::vk {

Device::Device(IContext& context)
    : m_context(context)
    , m_graphicsQueue(context.GetQueue(QueueType::Graphics))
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

    m_frameContexts.clear();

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
    pending.queue        = &queue;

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
        uint64_t& completedId = m_completedSubmissionIds[it->queue];

        if(it->signalFence && it->signalFence->GetCompletedValue() != 0)
        {
            completedId = std::max(completedId, it->submissionId);
        }

        if(it->submissionId <= completedId)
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

void Device::BeginFrame(uint32_t frameIndex, SemaphoreHandle acquireSemaphore, SemaphoreHandle releaseSemaphore, FenceHandle frameFence)
{
    if(m_frameActive)
    {
        SPARK_LOG_ERROR("[VulkanDevice] BeginFrame called while a frame is still active");
        return;
    }
    if(!acquireSemaphore || !releaseSemaphore || !frameFence)
    {
        SPARK_LOG_ERROR("[VulkanDevice] BeginFrame requires valid frame semaphores and fence");
        return;
    }

    if(m_frameContexts.size() <= frameIndex)
    {
        m_frameContexts.resize(static_cast<size_t>(frameIndex) + 1);
    }

    FrameContext& frame = m_frameContexts[frameIndex];
    frame.pendingCommandLists.clear();
    frame.usedCommandListCount = 0;
    frame.acquireSemaphore     = std::move(acquireSemaphore);
    frame.releaseSemaphore     = std::move(releaseSemaphore);
    frame.frameFence           = std::move(frameFence);

    m_currentFrameIndex = frameIndex;
    m_frameActive       = true;
}

CommandListHandle Device::RequestCommandList()
{
    if(!m_frameActive)
    {
        SPARK_LOG_ERROR("[VulkanDevice] RequestCommandList called outside a frame");
        return {};
    }

    FrameContext& frame = m_frameContexts[m_currentFrameIndex];
    if(frame.usedCommandListCount == frame.commandLists.size())
    {
        frame.commandLists.push_back(CreateCommandList(m_graphicsQueue));
        if(!frame.commandLists.back())
        {
            return {};
        }
    }
    return frame.commandLists[frame.usedCommandListCount++];
}

void Device::Submit(CommandListHandle& cmd)
{
    if(!m_frameActive || !cmd)
    {
        SPARK_LOG_ERROR("[VulkanDevice] Submit requires an active frame and a valid command list");
        return;
    }

    FrameContext& frame = m_frameContexts[m_currentFrameIndex];
    frame.pendingCommandLists.push_back(cmd);
    cmd.Reset();
}

void Device::EndFrame()
{
    if(!m_frameActive)
    {
        return;
    }

    FrameContext&   frame = m_frameContexts[m_currentFrameIndex];
    QueueSubmitDesc desc;
    desc.waitSemaphores.push_back({frame.acquireSemaphore, StageFlags::Transfer | StageFlags::ColorAttachment});
    desc.commandLists = std::move(frame.pendingCommandLists);
    desc.signalSemaphores.push_back({frame.releaseSemaphore, StageFlags::None});
    desc.signalFence = frame.frameFence;

    Submit(m_graphicsQueue, std::move(desc));

    frame.pendingCommandLists.clear();
    frame.usedCommandListCount = 0;
    m_frameActive              = false;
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
