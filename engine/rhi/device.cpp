#include "device.h"

#include "utils/log.h"

namespace spark::rhi {

Device::Device()
    : m_framebufferAllocator(*this)
{
}

Device::~Device()
{
    UnregisterSwapchainImages();
}

void Device::SetContext(const Context& context)
{
    m_context        = &context;
    m_instance       = context.GetInstance();
    m_physicalDevice = context.GetPhysicalDevice();
    m_device         = context.GetDevice();
    m_queueInfo      = context.GetQueueInfo();

    InitFrameContexts(2);
}

void Device::InitFrameContexts(uint32_t frameContextCount)
{
    m_frameContexts.clear();
    for(uint32_t frameContextIndex = 0; frameContextIndex < frameContextCount; ++frameContextIndex)
    {
        m_frameContexts.emplace_back(std::make_unique<FrameContext>(this, frameContextIndex));
    }
}

bool Device::NextFrameContext()
{
    m_frameContextIndex++;
    if(m_frameContextIndex >= m_frameContexts.size())
    {
        m_frameContextIndex = 0;
    }

    FrameContext& frame = GetFrameContext();
    frame.ready         = frame.Begin();
    return frame.ready;
}

SemaphoreHandle Device::RequestSemaphore(VkSemaphoreTypeKHR semaphoreType)
{
    if(semaphoreType != VK_SEMAPHORE_TYPE_BINARY_KHR)
        return nullptr;
    return MakeHandle<Semaphore>(m_device, semaphoreType);
}

VkQueue Device::GetPresentQueue() const
{
    const uint32_t graphicsIndex = static_cast<uint32_t>(QueueType::Graphics);
    if((m_queueInfo.presentableQueueMask & (1U << graphicsIndex)) == 0)
        return VK_NULL_HANDLE;
    return m_queueInfo.queues[graphicsIndex];
}

SemaphoreHandle Device::GetRenderAcquireSemaphore()
{
    return GetFrameContext().renderAcquireSemaphore;
}

bool Device::HasActiveSwapchainFrame() const
{
    return GetFrameContext().acquirePending;
}

bool Device::RegisterSwapchainImages(std::span<const VkImage>      images,
                                     VkExtent2D                    extent,
                                     VkFormat                      format,
                                     VkSurfaceTransformFlagBitsKHR transform,
                                     VkImageUsageFlags             usage)
{
    SPARK_ASSERT(m_swapchainImages.empty());
    if(images.empty() || extent.width == 0 || extent.height == 0 || format == VK_FORMAT_UNDEFINED
       || (usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0)
        return false;

    const ImageInfo imageInfo{
        .format    = format,
        .extent    = extent,
        .transform = transform,
        .usage     = usage,
    };

    std::vector<ImageHandle> swapchainImages;
    swapchainImages.reserve(images.size());
    for(auto* image : images)
    {
        auto backBuffer = MakeHandle<Image>(m_device, image, imageInfo);
        if(!backBuffer->IsValid())
        {
            SPARK_LOG_ERROR("Failed to create swapchain image wrapper.");
            return false;
        }
        swapchainImages.push_back(std::move(backBuffer));
    }
    m_swapchainImages = std::move(swapchainImages);
    return true;
}

void Device::UnregisterSwapchainImages()
{
    for(auto& frame : m_frameContexts)
    {
        frame->swapchainImageIndex = UINT32_MAX;
        frame->swapchainImageView  = nullptr;
        frame->acquirePending      = false;
        frame->renderFinishedSemaphore.Reset();
    }
    m_framebufferAllocator.Clear();
    m_swapchainImages.clear();
}

void Device::SetSwapchainImageIndex(uint32_t index)
{
    auto& frame = GetFrameContext();
    SPARK_ASSERT(index < m_swapchainImages.size());
    SPARK_ASSERT(frame.renderAcquireSemaphore && frame.renderAcquireSemaphore->IsValid());
    SPARK_ASSERT(frame.swapchainImageView == nullptr && !frame.acquirePending && !frame.renderFinishedSemaphore);
    frame.swapchainImageIndex = index;
    frame.swapchainImageView  = &m_swapchainImages[index]->GetView();
    frame.acquirePending      = true;
    ++m_frameId;
}

void Device::SetRenderFinishedSemaphore(SemaphoreHandle renderFinishedSemaphore)
{
    auto& frame = GetFrameContext();
    SPARK_ASSERT(renderFinishedSemaphore && renderFinishedSemaphore->IsValid());
    SPARK_ASSERT(!frame.renderFinishedSemaphore);
    frame.renderFinishedSemaphore = std::move(renderFinishedSemaphore);
}

bool Device::DrainPendingAcquire()
{
    auto& frame = GetFrameContext();
    if(!frame.acquirePending || !frame.renderAcquireSemaphore || !frame.renderAcquireSemaphore->IsValid())
        return true;

    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("Graphics queue is not available for acquire drain.");
        return false;
    }

    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkSubmitInfo         submitInfo{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores    = &frame.renderAcquireSemaphore->GetSemaphore();
    submitInfo.pWaitDstStageMask  = &stage;
    const VkResult result         = vkQueueSubmit(graphicsQueue, 1, &submitInfo, VK_NULL_HANDLE);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed while draining acquire semaphore ({})", static_cast<int>(result));
        return false;
    }

    frame.acquirePending = false;
    return true;
}

void Device::WaitIdle()
{
    VkQueue graphicsQueue = m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)];
    if(graphicsQueue != VK_NULL_HANDLE && vkQueueWaitIdle(graphicsQueue) != VK_SUCCESS)
        SPARK_LOG_ERROR("vkQueueWaitIdle failed.");
    if(vkDeviceWaitIdle(m_device) != VK_SUCCESS)
        SPARK_LOG_ERROR("vkDeviceWaitIdle failed.");
}

const ImageView& Device::GetSwapchainImageView() const
{
    const ImageView* view = GetFrameContext().swapchainImageView;
    SPARK_ASSERT(view != nullptr);
    return *view;
}

RenderPassInfo Device::GetSwapchainRenderPassInfo(SwapchainRenderPassType type) const
{
    SPARK_ASSERT(type == SwapchainRenderPassType::ColorOnly && HasActiveSwapchainFrame());
    RenderPassInfo info{};
    info.colorAttachments[0]      = &GetSwapchainImageView();
    info.colorAttachmentCount     = 1;
    info.colorAttachmentClearMask = 1;
    info.colorAttachmentStoreMask = 1;
    info.renderArea.extent        = info.colorAttachments[0]->GetImage().GetExtent();
    return info;
}

const RenderPass& Device::RequestRenderPass(const RenderPassInfo& renderPassInfo)
{
    const utils::Hash hash = RenderPass::CalculateHash(renderPassInfo);
    auto              it   = m_renderPasses.find(hash);
    if(it != m_renderPasses.end())
    {
        return *it->second;
    }

    auto renderPass = std::unique_ptr<RenderPass>(new RenderPass(hash, m_device, renderPassInfo));
    return *m_renderPasses.emplace(hash, std::move(renderPass)).first->second;
}

const Framebuffer& Device::RequestFramebuffer(const RenderPassInfo& renderPassInfo)
{
    return m_framebufferAllocator.RequestFramebuffer(renderPassInfo);
}

CommandBufferHandle Device::RequestCommandBuffer(CommandBufferType commandBufferType)
{
    if(!GetFrameContext().ready || commandBufferType != CommandBufferType::Generic)
        return nullptr;

    auto& pool   = GetFrameContext().commandPools[static_cast<size_t>(QueueType::Graphics)];
    auto  handle = pool.RequestCommandBuffer();
    if(!handle || !handle->Begin())
        return nullptr;

    handle->SetFrameId(m_frameId);
    return handle;
}

bool Device::Submit(CommandBufferHandle& cmd)
{
    auto& frameContext = GetFrameContext();
    if(!cmd || cmd->GetDevice() != this || cmd->GetFrameId() != m_frameId || cmd->IsRenderPassOpen()
       || cmd->GetSwapchainStageFlags() == 0 || !frameContext.acquirePending || !frameContext.renderAcquireSemaphore
       || !frameContext.renderAcquireSemaphore->IsValid() || !frameContext.renderFinishedSemaphore
       || !frameContext.renderFinishedSemaphore->IsValid())
        return false;

    if(!cmd->End())
        return false;

    if(!frameContext.fence || !frameContext.fence->IsValid())
    {
        SPARK_LOG_ERROR("Frame fence is not initialized.");
        return false;
    }

    const VkPipelineStageFlags stage = cmd->GetSwapchainStageFlags();
    VkSubmitInfo               info{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO};
    info.waitSemaphoreCount   = 1;
    info.pWaitSemaphores      = &frameContext.renderAcquireSemaphore->GetSemaphore();
    info.pWaitDstStageMask    = &stage;
    info.commandBufferCount   = 1;
    info.pCommandBuffers      = &cmd->GetCommandBuffer();
    info.signalSemaphoreCount = 1;
    info.pSignalSemaphores    = &frameContext.renderFinishedSemaphore->GetSemaphore();
    if(vkQueueSubmit(m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)], 1, &info, frameContext.fence->GetFence()) != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed.");
        return false;
    }

    frameContext.pending             = true;
    frameContext.acquirePending      = false;
    frameContext.swapchainImageIndex = UINT32_MAX;
    frameContext.swapchainImageView  = nullptr;
    frameContext.renderFinishedSemaphore.Reset();
    cmd.Reset();
    return true;
}

Device::FrameContext::FrameContext(Device* device, uint32_t frameContextIndex)
    : device(*device)
    , frameContextIndex(frameContextIndex)
    , commandPools{CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Graphics)]),
                   CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Compute)]),
                   CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Transfer)])}
    , fence(MakeHandle<Fence>(device->GetDevice()))
    , renderAcquireSemaphore(device->RequestSemaphore(VK_SEMAPHORE_TYPE_BINARY_KHR))
{
}

Device::FrameContext::~FrameContext()
{
    if(pending && fence && !fence->WaitFence())
        SPARK_LOG_ERROR("Failed to wait for frame fence during cleanup.");
}

bool Device::FrameContext::Begin()
{
    if(!fence || !fence->IsValid())
        return false;

    if(pending)
    {
        if(!fence->WaitFence())
            return false;
        pending = false;
        if(!fence->ResetFence())
            return false;
    }
    acquirePending      = false;
    swapchainImageIndex = UINT32_MAX;
    swapchainImageView  = nullptr;
    renderFinishedSemaphore.Reset();
    return commandPools[static_cast<uint8_t>(QueueType::Graphics)].Reset();
}

Device::FrameContext& Device::GetFrameContext() const
{
    SPARK_ASSERT(m_frameContextIndex < m_frameContexts.size());
    SPARK_ASSERT(m_frameContexts[m_frameContextIndex]);
    return *m_frameContexts[m_frameContextIndex];
}

}  // namespace spark::rhi
