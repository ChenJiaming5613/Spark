#include "device.h"

#include "utils/log.h"

namespace spark::rhi {

Device::Device()
    : m_framebufferAllocator(*this)
{
}

Device::~Device()
{
    CleanupSwapchain();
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
        return {};

    VkSemaphoreCreateInfo createInfo{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore           semaphore{};
    if(vkCreateSemaphore(m_device, &createInfo, nullptr, &semaphore) != VK_SUCCESS)
        return {};
    auto handle         = MakeHandle<Semaphore>();
    handle->m_device    = this;
    handle->m_semaphore = semaphore;
    return handle;
}

bool Device::InitSwapchain(std::span<const VkImage> images, VkExtent2D extent, VkFormat format, VkSurfaceTransformFlagBitsKHR transform, VkImageUsageFlags usage)
{
    SPARK_ASSERT(m_swapchainImages.empty());
    if(images.empty() || !extent.width || !extent.height || format == VK_FORMAT_UNDEFINED || !(usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT))
        return false;

    std::vector<ImageHandle> swapchainImages;
    swapchainImages.reserve(images.size());
    for(auto* image : images)
    {
        auto backBuffer         = MakeHandle<Image>();
        backBuffer->m_image     = image;
        backBuffer->m_format    = format;
        backBuffer->m_extent    = extent;
        backBuffer->m_transform = transform;
        backBuffer->m_usage     = usage;
        backBuffer->m_view      = MakeHandle<ImageView>();
        auto& view              = *backBuffer->m_view;
        view.m_device           = this;
        view.m_image            = backBuffer.Get();

        VkImageViewCreateInfo info{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        info.image            = image;
        info.viewType         = VK_IMAGE_VIEW_TYPE_2D;
        info.format           = format;
        info.subresourceRange = {
            .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1};

        VkImageView    handle = VK_NULL_HANDLE;
        const VkResult result = vkCreateImageView(m_device, &info, nullptr, &handle);
        if(result != VK_SUCCESS)
        {
            SPARK_LOG_ERROR("vkCreateImageView failed ({})", static_cast<int>(result));
            return false;
        }
        view.m_view = handle;
        swapchainImages.push_back(std::move(backBuffer));
    }
    m_swapchainImages = std::move(swapchainImages);
    return true;
}

void Device::CleanupSwapchain()
{
    m_swapchainImageIndex = UINT32_MAX;
    m_acquireSemaphore.Reset();
    m_releaseSemaphore.Reset();
    m_framebufferAllocator.Clear();
    m_swapchainImages.clear();
}

void Device::SetAcquireSemaphore(uint32_t index, SemaphoreHandle acquireSemaphore)
{
    SPARK_ASSERT(index < m_swapchainImages.size() && acquireSemaphore);
    SPARK_ASSERT(m_swapchainImageIndex == UINT32_MAX && !m_acquireSemaphore && !m_releaseSemaphore);
    m_swapchainImageIndex = index;
    m_acquireSemaphore    = std::move(acquireSemaphore);
    ++m_frameSerial;
}

SemaphoreHandle Device::ConsumeReleaseSemaphore()
{
    auto release = std::move(m_releaseSemaphore);
    if(release)
        m_swapchainImageIndex = UINT32_MAX;
    return release;
}

const ImageView& Device::GetSwapchainView() const
{
    SPARK_ASSERT(m_swapchainImageIndex < m_swapchainImages.size());
    return m_swapchainImages[m_swapchainImageIndex]->GetView();
}

RenderPassInfo Device::GetSwapchainRenderPass(SwapchainRenderPassType type) const
{
    SPARK_ASSERT(type == SwapchainRenderPassType::ColorOnly && m_acquireSemaphore);
    RenderPassInfo info{};
    info.colorAttachments[0] = &GetSwapchainView();
    info.numColorAttachments = 1;
    info.clearAttachments    = 1;
    info.storeAttachments    = 1;
    info.renderArea.extent   = info.colorAttachments[0]->GetImage().GetExtent();
    return info;
}

const RenderPass& Device::RequestRenderPass(const RenderPassInfo& renderPassInfo)
{
    const utils::Hash hash = RenderPass::CalculateHash(renderPassInfo);
    auto              it   = m_renderPasses.find(hash);
    if(it != m_renderPasses.end())
        return *it->second;

    auto renderPass = std::unique_ptr<RenderPass>(new RenderPass(hash, m_device, renderPassInfo));
    if(renderPass->GetRenderPass() == VK_NULL_HANDLE)
        return RenderPass::Null();
    return *m_renderPasses.emplace(hash, std::move(renderPass)).first->second;
}

const Framebuffer& Device::RequestFramebuffer(const RenderPassInfo& renderPassInfo)
{
    return m_framebufferAllocator.RequestFramebuffer(renderPassInfo);
}

CommandBufferHandle Device::RequestCommandBuffer(CommandBufferType commandBufferType)
{
    if(!GetFrameContext().ready || commandBufferType != CommandBufferType::Generic)
        return {};
    auto&                    pool = GetFrameContext().commandPools[static_cast<size_t>(QueueType::Graphics)];
    VkCommandBuffer          cmd  = pool.RequestCommandBuffer();
    VkCommandBufferBeginInfo beginInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if(cmd == VK_NULL_HANDLE || vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS)
        return {};
    auto handle           = MakeHandle<CommandBuffer>();
    handle->m_cmd         = cmd;
    handle->m_device      = this;
    handle->m_frameSerial = m_frameSerial;
    return handle;
}

bool Device::Submit(CommandBufferHandle& cmd)
{
    if(!cmd || cmd->m_device != this || cmd->m_frameSerial != m_frameSerial || cmd->m_renderPassOpen
       || !cmd->m_swapchainStages || !m_acquireSemaphore || m_releaseSemaphore)
        return false;

    const VkResult endResult = vkEndCommandBuffer(cmd->m_cmd);
    if(endResult != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkEndCommandBuffer failed ({})", static_cast<int>(endResult));
        return false;
    }

    SemaphoreHandle release = RequestSemaphore(VK_SEMAPHORE_TYPE_BINARY_KHR);
    if(!release)
    {
        SPARK_LOG_ERROR("Failed to request release semaphore.");
        return false;
    }

    auto& frame = GetFrameContext();
    if(frame.fence == VK_NULL_HANDLE)
    {
        SPARK_LOG_ERROR("Frame fence is not initialized.");
        release.Reset();
        return false;
    }

    const VkPipelineStageFlags stage            = cmd->m_swapchainStages;
    const VkSemaphore          releaseSemaphore = release->GetSemaphore();
    VkSubmitInfo               info{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO};
    info.waitSemaphoreCount   = 1;
    info.pWaitSemaphores      = &m_acquireSemaphore->GetSemaphore();
    info.pWaitDstStageMask    = &stage;
    info.commandBufferCount   = 1;
    info.pCommandBuffers      = &cmd->m_cmd;
    info.signalSemaphoreCount = 1;
    info.pSignalSemaphores    = &releaseSemaphore;
    const VkResult result = vkQueueSubmit(m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)], 1, &info, frame.fence);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed ({})", static_cast<int>(result));
        release.Reset();
        return false;
    }

    frame.pending       = true;
    frame.waitedAcquire = std::move(m_acquireSemaphore);
    m_releaseSemaphore  = std::move(release);
    cmd.Reset();
    return true;
}

Device::FrameContext::FrameContext(Device* device, uint32_t frameContextIndex)
    : device(*device)
    , frameContextIndex(frameContextIndex)
    , commandPools{CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Graphics)]),
                   CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Compute)]),
                   CommandPool(device, device->GetQueueInfo().queueFamilyIndices[static_cast<size_t>(QueueType::Transfer)])}
{
}

Device::FrameContext::~FrameContext()
{
    if(pending && fence != VK_NULL_HANDLE && vkWaitForFences(device.GetDevice(), 1, &fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
        SPARK_LOG_ERROR("Failed to wait for frame fence during cleanup.");
    if(fence != VK_NULL_HANDLE)
        vkDestroyFence(device.GetDevice(), fence, nullptr);
}

bool Device::FrameContext::Begin()
{
    if(fence == VK_NULL_HANDLE)
    {
        VkFenceCreateInfo info{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        return vkCreateFence(device.GetDevice(), &info, nullptr, &fence) == VK_SUCCESS;
    }
    if(pending)
    {
        if(vkWaitForFences(device.GetDevice(), 1, &fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
            return false;
        pending = false;
        waitedAcquire.Reset();
        if(vkResetFences(device.GetDevice(), 1, &fence) != VK_SUCCESS)
            return false;
    }
    return commandPools[static_cast<uint8_t>(QueueType::Graphics)].Reset();
}

Device::FrameContext& Device::GetFrameContext() const
{
    SPARK_ASSERT(m_frameContextIndex < m_frameContexts.size());
    SPARK_ASSERT(m_frameContexts[m_frameContextIndex]);
    return *m_frameContexts[m_frameContextIndex];
}

}  // namespace spark::rhi
