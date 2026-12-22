#include "command_buffer.h"
#include <algorithm>
#include <limits>
#include "buffer.h"
#include "device.h"
#include "graphics_pipeline.h"
#include "image.h"
#include "base/log.h"

namespace spark::rhi {

void CommandBufferDeleter::operator()(CommandBuffer* cmd)
{
    delete cmd;
}

CommandBuffer::CommandBuffer(Device& device, VkCommandBuffer cmd)
    : m_device(&device)
    , m_cmd(cmd)
{
}

void CommandBuffer::SetFrameId(uint64_t frameId)
{
    m_frameId = frameId;
}

void CommandBuffer::ResetPassState()
{
    m_boundGraphicsPipeline     = nullptr;
    m_colorAttachmentFormat     = VK_FORMAT_UNDEFINED;
    m_depthAttachmentFormat     = VK_FORMAT_UNDEFINED;
    m_renderArea                = {};
    m_viewportScissorConfigured = false;
    m_boundSets.fill(nullptr);
}

bool CommandBuffer::Fail()
{
    m_hasError = true;
    return false;
}

bool CommandBuffer::Begin(VkCommandBufferUsageFlags flags)
{
    if(m_device == nullptr || m_cmd == VK_NULL_HANDLE || m_recording)
    {
        SPARK_LOG_ERROR("Invalid command buffer state for begin.");
        return Fail();
    }

    VkCommandBufferBeginInfo beginInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    beginInfo.flags       = flags;
    const VkResult result = vkBeginCommandBuffer(m_cmd, &beginInfo);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkBeginCommandBuffer failed ({})", static_cast<int>(result));
        return Fail();
    }

    m_recording = true;
    m_hasError  = false;
    ResetPassState();
    return true;
}

bool CommandBuffer::End()
{
    if(!m_recording || m_renderPassOpen)
    {
        SPARK_LOG_ERROR("Invalid command buffer state for end.");
        return Fail();
    }

    const VkResult result = vkEndCommandBuffer(m_cmd);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkEndCommandBuffer failed ({})", static_cast<int>(result));
        return Fail();
    }

    m_recording = false;
    return !m_hasError;
}

bool CommandBuffer::BeginRenderPass(const RenderPassInfo& renderPassInfo, VkSubpassContents subPassContents)
{
    if(m_hasError)
        return false;
    ResetPassState();
    if(m_device == nullptr || !m_recording || m_renderPassOpen || m_frameId != m_device->GetFrameId())
    {
        SPARK_LOG_ERROR("Command buffer is not recording the current frame.");
        return Fail();
    }

    const uint32_t colorCount = renderPassInfo.colorAttachmentCount;
    if((colorCount == 0 && !renderPassInfo.depthStencilAttachment) || colorCount > MaxColorAttachmentCount)
    {
        SPARK_LOG_ERROR("Invalid color attachment count.");
        return Fail();
    }

    const uint32_t validColorMask = colorCount == 32 ? UINT32_MAX : ((1U << colorCount) - 1U);
    if((renderPassInfo.colorAttachmentClearMask & renderPassInfo.colorAttachmentLoadMask) != 0
       || ((renderPassInfo.colorAttachmentClearMask | renderPassInfo.colorAttachmentLoadMask | renderPassInfo.colorAttachmentStoreMask)
           & ~validColorMask)
              != 0)
    {
        SPARK_LOG_ERROR("Invalid color attachment ops.");
        return Fail();
    }

    bool hasSwapchainAttachment = false;
    for(uint32_t i = 0; i < colorCount; ++i)
    {
        const ImageView* view = renderPassInfo.colorAttachments[i];
        if(view == nullptr || !view->IsValid() || view->GetDevice() != m_device
           || (view->GetImage().GetUsage() & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) == 0)
        {
            SPARK_LOG_ERROR("Invalid color attachment.");
            return Fail();
        }
        hasSwapchainAttachment = hasSwapchainAttachment || view->GetImage().IsSwapchainImage();
    }
    if(hasSwapchainAttachment)
    {
        if(m_device->GetFrameContext().swapchainFrameState != Device::SwapchainFrameState::AcquirePending)
        {
            SPARK_LOG_ERROR("Missing swapchain synchronization.");
            return Fail();
        }
        const ImageView& acquired        = m_device->GetBackbufferImageView();
        bool             targetsAcquired = false;
        for(uint32_t i = 0; i < colorCount; ++i)
            targetsAcquired = targetsAcquired || renderPassInfo.colorAttachments[i] == &acquired;
        if(!targetsAcquired)
        {
            SPARK_LOG_ERROR("Render pass does not target the acquired swapchain image.");
            return Fail();
        }
    }

    const auto       flags = renderPassInfo.depthStencilOps;
    const auto       hasOp = [flags](RenderPassDepthStencilOps op) { return (flags & static_cast<uint32_t>(op)) != 0; };
    const ImageView* depthView = renderPassInfo.depthStencilAttachment;
    if(hasOp(RenderPassDepthStencilOps::Clear) && hasOp(RenderPassDepthStencilOps::Load))
    {
        SPARK_LOG_ERROR("Invalid depth/stencil render pass ops.");
        return Fail();
    }
    if(depthView == nullptr)
    {
        if(flags != 0)
        {
            SPARK_LOG_ERROR("Depth/stencil ops require a depth/stencil attachment.");
            return Fail();
        }
    }
    else
    {
        const VkImageAspectFlags aspectMask = depthView->GetAspectMask();
        if(!depthView->IsValid() || depthView->GetDevice() != m_device || !IsDepthStencilFormat(depthView->GetImage().GetFormat())
           || (depthView->GetImage().GetUsage() & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) == 0
           || (aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) == 0)
        {
            SPARK_LOG_ERROR("Invalid depth/stencil attachment.");
            return Fail();
        }
    }

    const auto extent = (colorCount ? renderPassInfo.colorAttachments[0] : depthView)->GetImage().GetExtent();
    for(uint32_t i = 0; i < colorCount; ++i)
    {
        const auto attachmentExtent = renderPassInfo.colorAttachments[i]->GetImage().GetExtent();
        if(attachmentExtent.width != extent.width || attachmentExtent.height != extent.height)
        {
            SPARK_LOG_ERROR("Color attachment extent does not match the first attachment.");
            return Fail();
        }
    }
    if(depthView != nullptr)
    {
        const auto depthExtent = depthView->GetImage().GetExtent();
        if(depthExtent.width != extent.width || depthExtent.height != extent.height)
        {
            SPARK_LOG_ERROR("Depth/stencil attachment extent does not match the color attachment.");
            return Fail();
        }
    }
    if(renderPassInfo.renderArea.offset.x != 0 || renderPassInfo.renderArea.offset.y != 0
       || renderPassInfo.renderArea.extent.width != extent.width || renderPassInfo.renderArea.extent.height != extent.height)
    {
        SPARK_LOG_ERROR("Render pass requires the full attachment area.");
        return Fail();
    }

    const RenderPass& renderPass = m_device->RequestRenderPass(renderPassInfo);
    if(renderPass.GetRenderPass() == VK_NULL_HANDLE)
        return Fail();
    const Framebuffer& framebuffer = m_device->RequestFramebuffer(renderPassInfo);
    if(framebuffer.GetFramebuffer() == VK_NULL_HANDLE)
        return Fail();

    VkClearValue clearValues[MaxColorAttachmentCount + 1]{};
    uint32_t     clearValueCount = 0;
    for(uint32_t i = 0; i < colorCount; ++i)
    {
        if((renderPassInfo.colorAttachmentClearMask & (1u << i)) != 0)
        {
            clearValues[i].color = renderPassInfo.clearColorValue[i];
            clearValueCount      = i + 1;
        }
    }
    if(renderPassInfo.depthStencilAttachment != nullptr && hasOp(RenderPassDepthStencilOps::Clear))
    {
        clearValues[colorCount].depthStencil = renderPassInfo.clearDepthStencilValue;
        clearValueCount                      = colorCount + 1;
    }

    VkRenderPassBeginInfo renderPassBeginInfo{.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    renderPassBeginInfo.renderPass      = renderPass.GetRenderPass();
    renderPassBeginInfo.framebuffer     = framebuffer.GetFramebuffer();
    renderPassBeginInfo.renderArea      = renderPassInfo.renderArea;
    renderPassBeginInfo.clearValueCount = clearValueCount;
    renderPassBeginInfo.pClearValues    = clearValueCount != 0 ? clearValues : nullptr;
    vkCmdBeginRenderPass(m_cmd, &renderPassBeginInfo, subPassContents);
    m_renderPassOpen = true;
    m_colorAttachmentFormat = colorCount ? renderPassInfo.colorAttachments[0]->GetImage().GetFormat() : VK_FORMAT_UNDEFINED;
    m_depthAttachmentFormat = depthView != nullptr ? depthView->GetImage().GetFormat() : VK_FORMAT_UNDEFINED;
    m_renderArea            = renderPassInfo.renderArea;
    if(hasSwapchainAttachment)
    {
        m_swapchainStageFlags |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    }
    return true;
}

void CommandBuffer::EndRenderPass()
{
    SPARK_ASSERT(m_renderPassOpen);
    vkCmdEndRenderPass(m_cmd);
    m_renderPassOpen = false;
    ResetPassState();
}

void CommandBuffer::BindGraphicsPipeline(const GraphicsPipeline& pipeline)
{
    if(m_hasError)
        return;
    if(!m_recording || !m_renderPassOpen || pipeline.GetDevice() != m_device || pipeline.GetPipeline() == VK_NULL_HANDLE
       || pipeline.GetColorAttachmentFormat() != m_colorAttachmentFormat || pipeline.GetDepthAttachmentFormat() != m_depthAttachmentFormat)
    {
        SPARK_LOG_ERROR("Cannot bind graphics pipeline in the current render pass state.");
        Fail();
        return;
    }

    const auto* oldLayout = m_boundGraphicsPipeline != nullptr ? m_boundGraphicsPipeline->GetPipelineLayout() : nullptr;
    const auto* newLayout = pipeline.GetPipelineLayout();
    const uint32_t keep = oldLayout != nullptr && newLayout != nullptr ? oldLayout->GetCompatibleSetCount(*newLayout) : 0;
    std::fill(m_boundSets.begin() + keep, m_boundSets.end(), nullptr);

    vkCmdBindPipeline(m_cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.GetPipeline());
    m_boundGraphicsPipeline = &pipeline;
}

void CommandBuffer::BindDescriptorSet(uint32_t set, const DescriptorSet& descriptorSet)
{
    BindDescriptorSet(set, descriptorSet, {});
}

void CommandBuffer::BindDescriptorSet(uint32_t set, const DescriptorSet& descriptorSet, std::span<const uint32_t> dynamicOffsets)
{
    if(m_hasError)
        return;
    if(!m_recording || !m_renderPassOpen || m_boundGraphicsPipeline == nullptr || set >= m_boundSets.size())
    {
        SPARK_LOG_ERROR("Cannot bind descriptor set {} in the current command buffer state.", set);
        Fail();
        return;
    }

    const PipelineLayout*      layout         = m_boundGraphicsPipeline->GetPipelineLayout();
    const DescriptorSetLayout* requiredLayout = layout != nullptr ? layout->GetDescriptorSetLayout(set) : nullptr;
    if(requiredLayout == nullptr || !descriptorSet.IsValid() || descriptorSet.GetDevice() != m_device
       || descriptorSet.GetLayout() != requiredLayout)
    {
        SPARK_LOG_ERROR("Descriptor set {} is absent or incompatible with the bound pipeline.", set);
        Fail();
        return;
    }

    for(const VkDescriptorSetLayoutBinding& binding : requiredLayout->GetBindings())
    {
        if(!descriptorSet.HasWrittenBinding(binding.binding))
        {
            SPARK_LOG_ERROR("Descriptor set {}, binding {} has unwritten elements.", set, binding.binding);
            Fail();
            return;
        }
    }

    if(!descriptorSet.ValidateDynamicOffsets(dynamicOffsets))
    {
        SPARK_LOG_ERROR("Invalid dynamic buffer offsets for descriptor set {}.", set);
        Fail();
        return;
    }

    const VkDescriptorSet nativeSet = descriptorSet.GetSet();
    vkCmdBindDescriptorSets(m_cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout->GetLayout(), set, 1, &nativeSet,
                            static_cast<uint32_t>(dynamicOffsets.size()), dynamicOffsets.data());
    descriptorSet.MarkFrozen();
    m_boundSets[set] = &descriptorSet;
}

void CommandBuffer::BindVertexBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset)
{
    const Buffer* ptr = &buffer;
    BindVertexBuffers(binding, std::span{&ptr, 1}, std::span{&offset, 1});
}

void CommandBuffer::BindVertexBuffers(uint32_t firstBinding, std::span<const Buffer* const> buffers, std::span<const VkDeviceSize> offsets)
{
    if(m_hasError)
        return;
    if(!m_recording || !m_renderPassOpen || buffers.empty() || buffers.size() != offsets.size())
    {
        SPARK_LOG_ERROR("Cannot bind vertex buffers in the current command buffer state.");
        Fail();
        return;
    }

    std::vector<VkBuffer> vkBuffers;
    vkBuffers.reserve(buffers.size());
    for(size_t i = 0; i < buffers.size(); ++i)
    {
        const Buffer* buffer = buffers[i];
        if(buffer == nullptr || !buffer->IsValid() || buffer->GetDevice() != m_device
           || (buffer->GetUsage() & VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) == 0 || offsets[i] > buffer->GetSize())
        {
            SPARK_LOG_ERROR("Cannot bind vertex buffer {} in the current command buffer state.", firstBinding + i);
            Fail();
            return;
        }
        vkBuffers.push_back(buffer->GetBuffer());
    }

    vkCmdBindVertexBuffers(m_cmd, firstBinding, static_cast<uint32_t>(vkBuffers.size()), vkBuffers.data(), offsets.data());
}

void CommandBuffer::BindIndexBuffer(const Buffer& buffer, VkDeviceSize offset, VkIndexType indexType)
{
    if(m_hasError)
        return;
    if(!m_recording || !m_renderPassOpen || !buffer.IsValid() || buffer.GetDevice() != m_device
       || (buffer.GetUsage() & VK_BUFFER_USAGE_INDEX_BUFFER_BIT) == 0 || offset > buffer.GetSize()
       || (indexType != VK_INDEX_TYPE_UINT16 && indexType != VK_INDEX_TYPE_UINT32))
    {
        SPARK_LOG_ERROR("Cannot bind index buffer in the current command buffer state.");
        Fail();
        return;
    }

    vkCmdBindIndexBuffer(m_cmd, buffer.GetBuffer(), offset, indexType);
}

void CommandBuffer::SetViewportAndScissor(VkRect2D area)
{
    if(m_hasError)
        return;
    if(!m_recording || !m_renderPassOpen || m_boundGraphicsPipeline == nullptr)
    {
        SPARK_LOG_ERROR("Cannot set viewport and scissor without a bound graphics pipeline.");
        Fail();
        return;
    }
    if(area.extent.width == 0 || area.extent.height == 0 || area.offset.x < 0 || area.offset.y < 0
       || area.offset.x < m_renderArea.offset.x || area.offset.y < m_renderArea.offset.y
       || static_cast<uint64_t>(area.offset.x) + area.extent.width
              > static_cast<uint64_t>(m_renderArea.offset.x) + m_renderArea.extent.width
       || static_cast<uint64_t>(area.offset.y) + area.extent.height
              > static_cast<uint64_t>(m_renderArea.offset.y) + m_renderArea.extent.height)
    {
        SPARK_LOG_ERROR("Viewport/scissor rectangle is outside the current render area.");
        Fail();
        return;
    }

    const VkViewport viewport{
        .x        = static_cast<float>(area.offset.x),
        .y        = static_cast<float>(area.offset.y),
        .width    = static_cast<float>(area.extent.width),
        .height   = static_cast<float>(area.extent.height),
        .minDepth = 0.0F,
        .maxDepth = 1.0F,
    };
    vkCmdSetViewport(m_cmd, 0, 1, &viewport);
    vkCmdSetScissor(m_cmd, 0, 1, &area);
    m_viewportScissorConfigured = true;
}

void CommandBuffer::PushConstants(VkShaderStageFlags stages, uint32_t offset, std::span<const std::byte> data)
{
    if(m_hasError)
        return;
    const PipelineLayout* layout = m_boundGraphicsPipeline != nullptr ? m_boundGraphicsPipeline->GetPipelineLayout() : nullptr;
    if(!m_recording || !m_renderPassOpen || layout == nullptr || !layout->IsValid() || layout->GetDevice() != m_device
       || stages == 0 || data.empty() || data.size() > std::numeric_limits<uint32_t>::max() || (offset % 4U) != 0
       || (data.size() % 4U) != 0)
    {
        SPARK_LOG_ERROR("Invalid push constants command state or data.");
        Fail();
        return;
    }

    const uint32_t     size      = static_cast<uint32_t>(data.size());
    const uint64_t     end       = static_cast<uint64_t>(offset) + size;
    const auto&        ranges    = layout->GetPushConstantRanges();
    VkShaderStageFlags remaining = stages;
    while(remaining != 0)
    {
        const VkShaderStageFlags stage = remaining & (~remaining + 1U);
        remaining &= ~stage;
        bool covered = false;
        for(const VkPushConstantRange& range : ranges)
        {
            if((range.stageFlags & stage) == 0)
                continue;
            const uint64_t rangeEnd = static_cast<uint64_t>(range.offset) + range.size;
            if(range.offset <= offset && end <= rangeEnd)
            {
                covered = true;
                break;
            }
        }
        if(!covered)
        {
            SPARK_LOG_ERROR("Push constant update is not authorized for one of the requested stages.");
            Fail();
            return;
        }
    }

    for(const VkPushConstantRange& range : ranges)
    {
        const uint64_t rangeEnd   = static_cast<uint64_t>(range.offset) + range.size;
        const bool     intersects = std::max<uint64_t>(range.offset, offset) < std::min<uint64_t>(rangeEnd, end);
        if(intersects && (range.stageFlags & ~stages) != 0)
        {
            SPARK_LOG_ERROR("Push constant update covers only part of a layout range's stages.");
            Fail();
            return;
        }
    }

    vkCmdPushConstants(m_cmd, layout->GetLayout(), stages, offset, size, data.data());
}

void CommandBuffer::Draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance)
{
    if(m_hasError)
        return;
    if(!m_recording || !m_renderPassOpen || m_boundGraphicsPipeline == nullptr)
    {
        SPARK_LOG_ERROR("Cannot draw without a bound pipeline.");
        Fail();
        return;
    }
    if(!ValidateResourceBindings())
    {
        Fail();
        return;
    }

    if(!m_viewportScissorConfigured)
    {
        SetViewportAndScissor(m_renderArea);
        if(m_hasError)
            return;
    }

    vkCmdDraw(m_cmd, vertexCount, instanceCount, firstVertex, firstInstance);
}

void CommandBuffer::DrawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance)
{
    if(m_hasError)
        return;
    if(!m_recording || !m_renderPassOpen || m_boundGraphicsPipeline == nullptr)
    {
        SPARK_LOG_ERROR("Cannot draw indexed without a bound pipeline.");
        Fail();
        return;
    }
    if(!ValidateResourceBindings())
    {
        Fail();
        return;
    }

    if(!m_viewportScissorConfigured)
    {
        SetViewportAndScissor(m_renderArea);
        if(m_hasError)
            return;
    }

    vkCmdDrawIndexed(m_cmd, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
}

void CommandBuffer::CopyBuffer(const Buffer& src, const Buffer& dst, VkDeviceSize srcOffset, VkDeviceSize dstOffset, VkDeviceSize size)
{
    if(m_hasError)
        return;
    if(!m_recording || m_renderPassOpen || !src.IsValid() || !dst.IsValid() || src.GetDevice() != m_device
       || dst.GetDevice() != m_device || (src.GetUsage() & VK_BUFFER_USAGE_TRANSFER_SRC_BIT) == 0
       || (dst.GetUsage() & VK_BUFFER_USAGE_TRANSFER_DST_BIT) == 0 || size == 0 || srcOffset > src.GetSize()
       || size > src.GetSize() - srcOffset || dstOffset > dst.GetSize() || size > dst.GetSize() - dstOffset)
    {
        SPARK_LOG_ERROR("Invalid buffer copy request.");
        Fail();
        return;
    }

    const VkBufferCopy copy{
        .srcOffset = srcOffset,
        .dstOffset = dstOffset,
        .size      = size,
    };
    vkCmdCopyBuffer(m_cmd, src.GetBuffer(), dst.GetBuffer(), 1, &copy);
}

void CommandBuffer::BufferBarrier(VkPipelineStageFlags srcStageMask,
                                  VkAccessFlags        srcAccessMask,
                                  VkPipelineStageFlags dstStageMask,
                                  VkAccessFlags        dstAccessMask,
                                  const Buffer&        buffer,
                                  VkDeviceSize         offset,
                                  VkDeviceSize         size)
{
    if(m_hasError)
        return;
    const VkDeviceSize rangeSize = size == VK_WHOLE_SIZE ? buffer.GetSize() - offset : size;
    if(!m_recording || !buffer.IsValid() || buffer.GetDevice() != m_device || rangeSize == 0
       || offset > buffer.GetSize() || rangeSize > buffer.GetSize() - offset)
    {
        SPARK_LOG_ERROR("Invalid buffer barrier request.");
        Fail();
        return;
    }

    const VkBufferMemoryBarrier barrier{
        .sType               = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask       = srcAccessMask,
        .dstAccessMask       = dstAccessMask,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .buffer              = buffer.GetBuffer(),
        .offset              = offset,
        .size                = size,
    };
    vkCmdPipelineBarrier(m_cmd, srcStageMask, dstStageMask, 0, 0, nullptr, 1, &barrier, 0, nullptr);
}

bool CommandBuffer::ValidateResourceBindings()
{
    const PipelineLayout* layout = m_boundGraphicsPipeline != nullptr ? m_boundGraphicsPipeline->GetPipelineLayout() : nullptr;
    if(layout == nullptr)
        return true;

    for(uint32_t set = 0; set < layout->GetDescriptorSetCount(); ++set)
    {
        if(m_boundSets[set] == nullptr)
        {
            SPARK_LOG_ERROR("Descriptor set {} is required by the bound pipeline.", set);
            return false;
        }
    }
    return true;
}

void CommandBuffer::ImageBarrier(const Image& image, const ImageBarrierInfo& info)
{
    if(m_hasError)
        return;
    const auto usageAllowsLayout = [](VkImageUsageFlags usage, VkImageLayout layout) {
        switch(layout)
        {
            case VK_IMAGE_LAYOUT_UNDEFINED:
            case VK_IMAGE_LAYOUT_GENERAL:
                return true;
            case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
                return (usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
            case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
                return (usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0;
            case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                return (usage & VK_IMAGE_USAGE_SAMPLED_BIT) != 0;
            case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
                return (usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0;
            case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
                return (usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0;
            default:
                return false;
        }
    };

    const uint32_t mipLevels = image.GetMipLevels();
    const bool validMipRange = info.subresourceRange.baseMipLevel < mipLevels
                               && (info.subresourceRange.levelCount == VK_REMAINING_MIP_LEVELS
                                   || (info.subresourceRange.levelCount > 0
                                       && info.subresourceRange.levelCount <= mipLevels - info.subresourceRange.baseMipLevel));

    if(!m_recording || m_renderPassOpen || !image.IsValid() || image.GetDevice() != m_device || info.srcStageMask == 0
       || info.dstStageMask == 0 || info.newLayout == VK_IMAGE_LAYOUT_UNDEFINED || info.newLayout == VK_IMAGE_LAYOUT_PREINITIALIZED
       || info.subresourceRange.aspectMask != image.GetView().GetAspectMask() || !validMipRange
       || info.subresourceRange.baseArrayLayer != 0 || info.subresourceRange.layerCount != 1
       || !usageAllowsLayout(image.GetUsage(), info.oldLayout) || !usageAllowsLayout(image.GetUsage(), info.newLayout))
    {
        SPARK_LOG_ERROR("Invalid image barrier request.");
        Fail();
        return;
    }

    const VkImageMemoryBarrier barrier{
        .sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask       = info.srcAccessMask,
        .dstAccessMask       = info.dstAccessMask,
        .oldLayout           = info.oldLayout,
        .newLayout           = info.newLayout,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image               = image.GetImage(),
        .subresourceRange    = info.subresourceRange,
    };
    vkCmdPipelineBarrier(m_cmd, info.srcStageMask, info.dstStageMask, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void CommandBuffer::CopyBufferToImage(const Buffer& src, const Image& dst, VkImageLayout dstLayout, const VkBufferImageCopy& region)
{
    if(m_hasError)
        return;
    const VkFormat format     = dst.GetFormat();
    uint32_t       blockW     = 0U;
    uint32_t       blockH     = 0U;
    uint32_t       blockBytes = 0U;
    switch(format)
    {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            blockW     = 1U;
            blockH     = 1U;
            blockBytes = 4U;
            break;
        case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
        case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:
        case VK_FORMAT_BC4_UNORM_BLOCK:
            blockW     = 4U;
            blockH     = 4U;
            blockBytes = 8U;
            break;
        case VK_FORMAT_BC3_UNORM_BLOCK:
        case VK_FORMAT_BC3_SRGB_BLOCK:
        case VK_FORMAT_BC5_UNORM_BLOCK:
        case VK_FORMAT_BC7_UNORM_BLOCK:
        case VK_FORMAT_BC7_SRGB_BLOCK:
            blockW     = 4U;
            blockH     = 4U;
            blockBytes = 16U;
            break;
        default:
            break;
    }

    if(!m_recording || m_renderPassOpen || !src.IsValid() || !dst.IsValid() || src.GetDevice() != m_device
       || dst.GetDevice() != m_device || (src.GetUsage() & VK_BUFFER_USAGE_TRANSFER_SRC_BIT) == 0
       || (dst.GetUsage() & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0 || blockBytes == 0U || dstLayout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
       || region.bufferRowLength != 0 || region.bufferImageHeight != 0 || region.bufferOffset % blockBytes != 0
       || region.bufferOffset > src.GetSize() || region.imageSubresource.aspectMask != VK_IMAGE_ASPECT_COLOR_BIT
       || region.imageSubresource.mipLevel >= dst.GetMipLevels() || region.imageSubresource.baseArrayLayer != 0
       || region.imageSubresource.layerCount != 1 || region.imageOffset.x < 0 || region.imageOffset.y < 0
       || region.imageOffset.z != 0 || region.imageExtent.width == 0 || region.imageExtent.height == 0
       || region.imageExtent.depth != 1)
    {
        SPARK_LOG_ERROR("Invalid buffer to image copy request.");
        Fail();
        return;
    }

    const VkExtent2D extent = dst.GetMipExtent(region.imageSubresource.mipLevel);
    if(static_cast<uint64_t>(region.imageOffset.x) + region.imageExtent.width > extent.width
       || static_cast<uint64_t>(region.imageOffset.y) + region.imageExtent.height > extent.height)
    {
        SPARK_LOG_ERROR("Image copy region exceeds the image extent.");
        Fail();
        return;
    }

    if(blockW > 1U)
    {
        const bool offsetAligned = (region.imageOffset.x % static_cast<int32_t>(blockW) == 0)
                                   && (region.imageOffset.y % static_cast<int32_t>(blockH) == 0);
        const bool widthValid = (region.imageExtent.width % blockW == 0U)
                                || (static_cast<uint64_t>(region.imageOffset.x) + region.imageExtent.width == extent.width);
        const bool heightValid = (region.imageExtent.height % blockH == 0U)
                                 || (static_cast<uint64_t>(region.imageOffset.y) + region.imageExtent.height == extent.height);
        if(!offsetAligned || !widthValid || !heightValid)
        {
            SPARK_LOG_ERROR("Compressed image copy region must align to block boundaries.");
            Fail();
            return;
        }
    }

    const uint64_t blocksX   = (static_cast<uint64_t>(region.imageExtent.width) + blockW - 1U) / blockW;
    const uint64_t blocksY   = (static_cast<uint64_t>(region.imageExtent.height) + blockH - 1U) / blockH;
    const uint64_t copyBytes = blocksX * blocksY * blockBytes;
    const uint64_t available = static_cast<uint64_t>(src.GetSize() - region.bufferOffset);
    if(copyBytes > available)
    {
        SPARK_LOG_ERROR("Image copy region exceeds the staging buffer range.");
        Fail();
        return;
    }

    vkCmdCopyBufferToImage(m_cmd, src.GetBuffer(), dst.GetImage(), dstLayout, 1, &region);
}

void CommandBuffer::CopyImageToBuffer(const Image& src, VkImageLayout srcLayout, const Buffer& dst, const VkBufferImageCopy& region)
{
    if(m_hasError)
        return;
    const VkFormat format          = src.GetFormat();
    const bool     supportedFormat = format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_B8G8R8A8_UNORM
                                     || format == VK_FORMAT_R8G8B8A8_SRGB || format == VK_FORMAT_B8G8R8A8_SRGB;
    if(!m_recording || m_renderPassOpen || !src.IsValid() || !dst.IsValid() || src.GetDevice() != m_device
       || dst.GetDevice() != m_device || (src.GetUsage() & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) == 0
       || (dst.GetUsage() & VK_BUFFER_USAGE_TRANSFER_DST_BIT) == 0 || !supportedFormat || srcLayout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
       || region.bufferRowLength != 0 || region.bufferImageHeight != 0 || region.bufferOffset % 4 != 0
       || region.bufferOffset > dst.GetSize() || region.imageSubresource.aspectMask != VK_IMAGE_ASPECT_COLOR_BIT
       || region.imageSubresource.mipLevel >= src.GetMipLevels() || region.imageSubresource.baseArrayLayer != 0
       || region.imageSubresource.layerCount != 1 || region.imageOffset.x < 0 || region.imageOffset.y < 0
       || region.imageOffset.z != 0 || region.imageExtent.width == 0 || region.imageExtent.height == 0
       || region.imageExtent.depth != 1)
    {
        SPARK_LOG_ERROR("Invalid image to buffer copy request.");
        Fail();
        return;
    }

    const VkExtent2D extent = src.GetMipExtent(region.imageSubresource.mipLevel);
    if(static_cast<uint64_t>(region.imageOffset.x) + region.imageExtent.width > extent.width
       || static_cast<uint64_t>(region.imageOffset.y) + region.imageExtent.height > extent.height)
    {
        SPARK_LOG_ERROR("Image copy region exceeds the source image extent.");
        Fail();
        return;
    }

    const uint64_t rowBytes  = static_cast<uint64_t>(region.imageExtent.width) * 4U;
    const uint64_t copyBytes = rowBytes * region.imageExtent.height;
    const uint64_t available = static_cast<uint64_t>(dst.GetSize() - region.bufferOffset);
    if(copyBytes > available)
    {
        SPARK_LOG_ERROR("Image copy region exceeds the readback buffer range.");
        Fail();
        return;
    }

    vkCmdCopyImageToBuffer(m_cmd, src.GetImage(), srcLayout, dst.GetBuffer(), 1, &region);
}

void CommandBuffer::BlitImage(const Image& src, VkImageLayout srcLayout, const Image& dst, VkImageLayout dstLayout, const VkImageBlit& region, VkFilter filter)
{
    if(m_hasError)
        return;
    const auto validBlitOffsets = [](const VkOffset3D(&offsets)[2], VkExtent2D extent) {
        const auto inRange = [](int32_t value, uint32_t limit) {
            return value >= 0 && static_cast<uint32_t>(value) <= limit;
        };
        return inRange(offsets[0].x, extent.width) && inRange(offsets[1].x, extent.width)
               && inRange(offsets[0].y, extent.height) && inRange(offsets[1].y, extent.height)
               && offsets[0].x != offsets[1].x && offsets[0].y != offsets[1].y && offsets[0].z == 0 && offsets[1].z == 1;
    };

    if(!m_recording || m_renderPassOpen || !src.IsValid() || !dst.IsValid() || src.GetDevice() != m_device || dst.GetDevice() != m_device
       || (src.GetUsage() & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) == 0 || (dst.GetUsage() & VK_IMAGE_USAGE_TRANSFER_DST_BIT) == 0
       || (srcLayout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && srcLayout != VK_IMAGE_LAYOUT_GENERAL)
       || (dstLayout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && dstLayout != VK_IMAGE_LAYOUT_GENERAL)
       || (filter != VK_FILTER_NEAREST && filter != VK_FILTER_LINEAR)
       || region.srcSubresource.aspectMask != src.GetView().GetAspectMask()
       || region.dstSubresource.aspectMask != dst.GetView().GetAspectMask()
       || region.srcSubresource.mipLevel >= src.GetMipLevels() || region.dstSubresource.mipLevel >= dst.GetMipLevels()
       || region.srcSubresource.baseArrayLayer != 0 || region.srcSubresource.layerCount != 1
       || region.dstSubresource.baseArrayLayer != 0 || region.dstSubresource.layerCount != 1
       || !validBlitOffsets(region.srcOffsets, src.GetMipExtent(region.srcSubresource.mipLevel))
       || !validBlitOffsets(region.dstOffsets, dst.GetMipExtent(region.dstSubresource.mipLevel)))
    {
        SPARK_LOG_ERROR("Invalid image blit request.");
        Fail();
        return;
    }

    if(filter == VK_FILTER_LINEAR
       && (!m_device->SupportsLinearBlit(src.GetFormat()) || !m_device->SupportsLinearBlit(dst.GetFormat())))
    {
        SPARK_LOG_ERROR("Linear blit is not supported for the requested image format.");
        Fail();
        return;
    }

    vkCmdBlitImage(m_cmd, src.GetImage(), srcLayout, dst.GetImage(), dstLayout, 1, &region, filter);
}

void CommandBuffer::GenerateMipmaps(const Image& image, VkImageLayout baseLevelLayout, VkPipelineStageFlags srcStageMask, VkAccessFlags srcAccessMask)
{
    if(m_hasError)
        return;
    if(!m_recording || m_renderPassOpen || !image.IsValid() || image.GetDevice() != m_device || image.GetMipLevels() <= 1
       || (image.GetUsage() & (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT))
              != (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)
       || srcStageMask == 0 || baseLevelLayout == VK_IMAGE_LAYOUT_UNDEFINED
       || baseLevelLayout == VK_IMAGE_LAYOUT_PREINITIALIZED || !m_device->SupportsLinearBlit(image.GetFormat()))
    {
        SPARK_LOG_ERROR("Invalid mipmap generation request.");
        Fail();
        return;
    }

    const VkImageAspectFlags aspect    = image.GetView().GetAspectMask();
    const uint32_t           mipLevels = image.GetMipLevels();

    ImageBarrier(image, {.srcStageMask     = srcStageMask,
                         .srcAccessMask    = srcAccessMask,
                         .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                         .dstAccessMask    = VK_ACCESS_TRANSFER_READ_BIT,
                         .oldLayout        = baseLevelLayout,
                         .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         .subresourceRange = {aspect, 0, 1, 0, 1}});
    ImageBarrier(image, {.srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         .srcAccessMask    = 0,
                         .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                         .dstAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                         .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                         .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                         .subresourceRange = {aspect, 1, mipLevels - 1, 0, 1}});
    if(m_hasError)
        return;

    for(uint32_t level = 1; level < mipLevels; ++level)
    {
        const VkExtent2D  srcExtent = image.GetMipExtent(level - 1);
        const VkExtent2D  dstExtent = image.GetMipExtent(level);
        const VkImageBlit blit{
            .srcSubresource = {aspect, level - 1, 0, 1},
            .srcOffsets = {{0, 0, 0}, {static_cast<int32_t>(srcExtent.width), static_cast<int32_t>(srcExtent.height), 1}},
            .dstSubresource = {aspect, level, 0, 1},
            .dstOffsets = {{0, 0, 0}, {static_cast<int32_t>(dstExtent.width), static_cast<int32_t>(dstExtent.height), 1}},
        };

        BlitImage(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, blit, VK_FILTER_LINEAR);
        ImageBarrier(image, {.srcStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                             .srcAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                             .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                             .dstAccessMask    = VK_ACCESS_TRANSFER_READ_BIT,
                             .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                             .subresourceRange = {aspect, level, 1, 0, 1}});
        if(m_hasError)
            return;
    }
}

}  // namespace spark::rhi
