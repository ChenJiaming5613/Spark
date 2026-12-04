#include "device.h"

#include "utils/log.h"

namespace spark::rhi {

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

void Device::NextFrameContext()
{
    m_frameContextIndex++;
    if(m_frameContextIndex >= m_frameContexts.size())
    {
        m_frameContextIndex = 0;
    }

    m_frameReady = GetFrameContext().Begin();
}

SemaphoreHandle Device::RequestSemaphore(VkSemaphoreTypeKHR semaphoreType)
{
    if(semaphoreType != VK_SEMAPHORE_TYPE_BINARY_KHR)
        return {};

    VkSemaphoreCreateInfo info{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    VkSemaphore           semaphore{};
    if(vkCreateSemaphore(m_device, &info, nullptr, &semaphore) != VK_SUCCESS)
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
    for(auto image : images)
    {
        auto backbuffer         = MakeHandle<Image>();
        backbuffer->m_image     = image;
        backbuffer->m_format    = format;
        backbuffer->m_extent    = extent;
        backbuffer->m_transform = transform;
        backbuffer->m_usage     = usage;
        backbuffer->m_view      = MakeHandle<ImageView>();
        auto& view              = *backbuffer->m_view;
        view.m_device           = this;
        view.m_image            = backbuffer.Get();

        VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        info.image            = image;
        info.viewType         = VK_IMAGE_VIEW_TYPE_2D;
        info.format           = format;
        info.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        VkImageView    handle = VK_NULL_HANDLE;
        const VkResult result = vkCreateImageView(m_device, &info, nullptr, &handle);
        if(result != VK_SUCCESS)
        {
            SPARK_LOG_ERROR("vkCreateImageView failed ({})", static_cast<int>(result));
            return false;
        }
        view.m_view = handle;
        swapchainImages.push_back(std::move(backbuffer));
    }
    m_swapchainImages = std::move(swapchainImages);
    m_framebuffers.reserve(m_swapchainImages.size());
    return true;
}

void Device::DeinitSwapchain()
{
    m_swapchainImageIndex = UINT32_MAX;
    m_acquireSemaphore.Reset();
    m_presentWaitSemaphore.Reset();
    m_releaseSemaphore.Reset();
    for(const auto& framebuffer : m_framebuffers)
        vkDestroyFramebuffer(m_device, framebuffer.framebuffer, nullptr);
    m_framebuffers.clear();
    if(m_swapchainRenderPass != VK_NULL_HANDLE)
    {
        vkDestroyRenderPass(m_device, m_swapchainRenderPass, nullptr);
        m_swapchainRenderPass = VK_NULL_HANDLE;
    }
    m_swapchainImages.clear();
}

void Device::SetSwapchainSync(uint32_t imageIndex, SemaphoreHandle acquire, SemaphoreHandle presentWait)
{
    SPARK_ASSERT(imageIndex < m_swapchainImages.size() && acquire && presentWait);
    SPARK_ASSERT(m_swapchainImageIndex == UINT32_MAX && !m_acquireSemaphore && !m_presentWaitSemaphore && !m_releaseSemaphore);
    m_swapchainImageIndex   = imageIndex;
    m_acquireSemaphore      = std::move(acquire);
    m_presentWaitSemaphore = std::move(presentWait);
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

VkRenderPass Device::RequestRenderPass(const RenderPassInfo& info)
{
    if(m_swapchainRenderPass != VK_NULL_HANDLE)
        return m_swapchainRenderPass;

    VkAttachmentDescription color{};
    color.format         = info.colorAttachments[0]->GetImage().GetFormat();
    color.samples        = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout  = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout    = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription  subpass{};
    subpass.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments    = &ref;

    VkSubpassDependency dependency{};
    dependency.srcSubpass    = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass    = 0;
    dependency.srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    pass.attachmentCount = 1;
    pass.pAttachments    = &color;
    pass.subpassCount    = 1;
    pass.pSubpasses      = &subpass;
    pass.dependencyCount = 1;
    pass.pDependencies   = &dependency;

    VkRenderPass   handle = VK_NULL_HANDLE;
    const VkResult result = vkCreateRenderPass(m_device, &pass, nullptr, &handle);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateRenderPass failed ({})", static_cast<int>(result));
        return VK_NULL_HANDLE;
    }
    m_swapchainRenderPass = handle;
    return handle;
}

VkFramebuffer Device::RequestFramebuffer(VkRenderPass renderPass, const RenderPassInfo& info)
{
    const auto              extent = info.colorAttachments[0]->GetImage().GetExtent();
    const auto              view   = info.colorAttachments[0]->GetView();
    for(const auto& cached : m_framebuffers)
    {
        if(cached.renderPass == renderPass && cached.attachment == view
           && cached.extent.width == extent.width && cached.extent.height == extent.height)
            return cached.framebuffer;
    }

    VkFramebufferCreateInfo framebuffer{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    framebuffer.renderPass      = renderPass;
    framebuffer.attachmentCount = 1;
    framebuffer.pAttachments    = &view;
    framebuffer.width           = extent.width;
    framebuffer.height          = extent.height;
    framebuffer.layers          = 1;

    VkFramebuffer  handle = VK_NULL_HANDLE;
    const VkResult result = vkCreateFramebuffer(m_device, &framebuffer, nullptr, &handle);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkCreateFramebuffer failed ({})", static_cast<int>(result));
        return VK_NULL_HANDLE;
    }
    m_framebuffers.push_back({renderPass, view, extent, handle});
    return handle;
}

CommandBufferHandle Device::RequestCommandBuffer(CommandBufferType commandBufferType)
{
    if(!m_frameReady || commandBufferType != CommandBufferType::Generic)
        return {};
    auto&                    pool = GetFrameContext().commandPools[static_cast<size_t>(QueueType::Graphics)].front();
    auto                     cmd  = pool.RequestCommandBuffer();
    VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if(!cmd || vkBeginCommandBuffer(cmd, &info) != VK_SUCCESS)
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
       || !cmd->m_swapchainStages || !m_acquireSemaphore || !m_presentWaitSemaphore)
        return false;

    const VkResult endResult = vkEndCommandBuffer(cmd->m_cmd);
    if(endResult != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkEndCommandBuffer failed ({})", static_cast<int>(endResult));
        return false;
    }

    auto&                      frame = GetFrameContext();
    const VkPipelineStageFlags stage = cmd->m_swapchainStages;
    VkSubmitInfo               info{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    info.waitSemaphoreCount   = 1;
    info.pWaitSemaphores      = &m_acquireSemaphore->GetSemaphore();
    info.pWaitDstStageMask    = &stage;
    info.commandBufferCount   = 1;
    info.pCommandBuffers      = &cmd->m_cmd;
    info.signalSemaphoreCount = 1;
    info.pSignalSemaphores    = &m_presentWaitSemaphore->GetSemaphore();
    const VkResult result = vkQueueSubmit(m_queueInfo.queues[static_cast<size_t>(QueueType::Graphics)], 1, &info, frame.fence);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkQueueSubmit failed ({})", static_cast<int>(result));
        return false;
    }

    frame.pending       = true;
    frame.waitedAcquire = std::move(m_acquireSemaphore);
    m_releaseSemaphore  = std::move(m_presentWaitSemaphore);
    cmd.Reset();
    return true;
}

Device::FrameContext::FrameContext(Device* device, uint32_t frameContextIndex)
    : device(*device)
    , frameContextIndex(frameContextIndex)
{
    for(uint8_t i = 0; i < static_cast<uint8_t>(QueueType::Count); ++i)
    {
        commandPools[i].reserve(device->m_threadCount);
        for(uint32_t j = 0; j < device->m_threadCount; ++j)
        {
            commandPools[i].emplace_back(device, device->GetQueueInfo().queueFamilyIndices[i]);
        }
    }
}

Device::FrameContext::~FrameContext()
{
    if(pending && vkWaitForFences(device.GetDevice(), 1, &fence, VK_TRUE, UINT64_MAX) != VK_SUCCESS)
        SPARK_LOG_ERROR("Failed to wait for frame fence during cleanup.");
    if(fence)
        vkDestroyFence(device.GetDevice(), fence, nullptr);
}

bool Device::FrameContext::Begin()
{
    if(!fence)
    {
        VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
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
    return commandPools[static_cast<uint8_t>(QueueType::Graphics)].front().Reset();
}

Device::FrameContext& Device::GetFrameContext() const
{
    SPARK_ASSERT(m_frameContextIndex < m_frameContexts.size());
    SPARK_ASSERT(m_frameContexts[m_frameContextIndex]);
    return *m_frameContexts[m_frameContextIndex];
}

}  // namespace spark::rhi
