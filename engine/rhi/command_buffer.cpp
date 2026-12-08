#include "command_buffer.h"
#include "buffer.h"
#include "device.h"
#include "graphics_pipeline.h"
#include "utils/log.h"

namespace spark::rhi {

void CommandBufferDeleter::operator()(CommandBuffer* cmd)
{
    delete cmd;
}

CommandBuffer::CommandBuffer(Device* device, VkCommandBuffer cmd)
    : m_device(device)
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
    m_renderArea                = {};
    m_viewportScissorConfigured = false;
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
    ResetPassState();
    if(m_device == nullptr || m_renderPassOpen || m_frameId != m_device->GetFrameId()
       || m_device->GetFrameContext().swapchainFrameState != Device::SwapchainFrameState::AcquirePending)
    {
        SPARK_LOG_ERROR("Invalid command buffer or missing swapchain synchronization.");
        return Fail();
    }

    const uint32_t colorCount = renderPassInfo.colorAttachmentCount;
    if(colorCount == 0 || colorCount > MaxColorAttachmentCount)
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
        if(renderPassInfo.colorAttachments[i] == nullptr)
        {
            SPARK_LOG_ERROR("Null color attachment.");
            return Fail();
        }
        hasSwapchainAttachment =
            hasSwapchainAttachment || renderPassInfo.colorAttachments[i] == &m_device->GetSwapchainImageView();
    }
    if(!hasSwapchainAttachment)
    {
        SPARK_LOG_ERROR("Render pass does not target the current swapchain image.");
        return Fail();
    }

    const auto flags = renderPassInfo.depthStencilOps;
    const auto hasOp = [flags](RenderPassDepthStencilOps op) { return (flags & static_cast<uint32_t>(op)) != 0; };
    if(hasOp(RenderPassDepthStencilOps::Clear) && hasOp(RenderPassDepthStencilOps::Load))
    {
        SPARK_LOG_ERROR("Invalid depth/stencil render pass ops.");
        return Fail();
    }

    const auto extent = m_device->GetSwapchainImageView().GetImage().GetExtent();
    for(uint32_t i = 0; i < colorCount; ++i)
    {
        const auto attachmentExtent = renderPassInfo.colorAttachments[i]->GetImage().GetExtent();
        if(attachmentExtent.width != extent.width || attachmentExtent.height != extent.height)
        {
            SPARK_LOG_ERROR("Color attachment extent does not match the swapchain.");
            return Fail();
        }
    }
    if(renderPassInfo.renderArea.offset.x != 0 || renderPassInfo.renderArea.offset.y != 0
       || renderPassInfo.renderArea.extent.width != extent.width || renderPassInfo.renderArea.extent.height != extent.height)
    {
        SPARK_LOG_ERROR("Swapchain clear requires the full render area.");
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
    m_renderPassOpen        = true;
    m_colorAttachmentFormat = renderPassInfo.colorAttachments[0]->GetImage().GetFormat();
    m_renderArea            = renderPassInfo.renderArea;
    m_swapchainStageFlags |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    return true;
}

void CommandBuffer::EndRenderPass()
{
    SPARK_ASSERT(m_renderPassOpen);
    vkCmdEndRenderPass(m_cmd);
    m_renderPassOpen = false;
    ResetPassState();
}

bool CommandBuffer::BindGraphicsPipeline(const GraphicsPipeline& pipeline)
{
    if(!m_recording || !m_renderPassOpen || pipeline.GetDevice() != m_device || pipeline.GetPipeline() == VK_NULL_HANDLE
       || pipeline.GetColorAttachmentFormat() != m_colorAttachmentFormat)
    {
        SPARK_LOG_ERROR("Cannot bind graphics pipeline in the current render pass state.");
        return Fail();
    }

    vkCmdBindPipeline(m_cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.GetPipeline());
    m_boundGraphicsPipeline = &pipeline;
    return true;
}

bool CommandBuffer::BindVertexBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset)
{
    if(!m_recording || !m_renderPassOpen || !buffer.IsValid() || offset > buffer.GetSize())
    {
        SPARK_LOG_ERROR("Cannot bind vertex buffer in the current command buffer state.");
        return Fail();
    }

    const VkBuffer vkBuffer = buffer.GetBuffer();
    vkCmdBindVertexBuffers(m_cmd, binding, 1, &vkBuffer, &offset);
    return true;
}

bool CommandBuffer::BindIndexBuffer(const Buffer& buffer, VkDeviceSize offset, VkIndexType indexType)
{
    if(!m_recording || !m_renderPassOpen || !buffer.IsValid() || offset > buffer.GetSize()
       || (indexType != VK_INDEX_TYPE_UINT16 && indexType != VK_INDEX_TYPE_UINT32))
    {
        SPARK_LOG_ERROR("Cannot bind index buffer in the current command buffer state.");
        return Fail();
    }

    vkCmdBindIndexBuffer(m_cmd, buffer.GetBuffer(), offset, indexType);
    return true;
}

bool CommandBuffer::SetViewportAndScissor(VkRect2D area)
{
    if(!m_recording || !m_renderPassOpen || m_boundGraphicsPipeline == nullptr)
    {
        SPARK_LOG_ERROR("Cannot set viewport and scissor without a bound graphics pipeline.");
        return Fail();
    }
    if(area.extent.width == 0 || area.extent.height == 0 || area.offset.x < 0 || area.offset.y < 0
       || area.offset.x < m_renderArea.offset.x || area.offset.y < m_renderArea.offset.y
       || static_cast<uint64_t>(area.offset.x) + area.extent.width
              > static_cast<uint64_t>(m_renderArea.offset.x) + m_renderArea.extent.width
       || static_cast<uint64_t>(area.offset.y) + area.extent.height
              > static_cast<uint64_t>(m_renderArea.offset.y) + m_renderArea.extent.height)
    {
        SPARK_LOG_ERROR("Viewport/scissor rectangle is outside the current render area.");
        return Fail();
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
    return true;
}

bool CommandBuffer::Draw(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstVertex, uint32_t firstInstance)
{
    if(!m_recording || !m_renderPassOpen || m_boundGraphicsPipeline == nullptr)
    {
        SPARK_LOG_ERROR("Cannot draw without a bound pipeline.");
        return Fail();
    }

    if(!m_viewportScissorConfigured && !SetViewportAndScissor(m_renderArea))
        return Fail();

    vkCmdDraw(m_cmd, vertexCount, instanceCount, firstVertex, firstInstance);
    return true;
}

bool CommandBuffer::DrawIndexed(uint32_t indexCount, uint32_t instanceCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance)
{
    if(!m_recording || !m_renderPassOpen || m_boundGraphicsPipeline == nullptr)
    {
        SPARK_LOG_ERROR("Cannot draw indexed without a bound pipeline.");
        return Fail();
    }

    if(!m_viewportScissorConfigured && !SetViewportAndScissor(m_renderArea))
        return Fail();

    vkCmdDrawIndexed(m_cmd, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
    return true;
}

bool CommandBuffer::CopyBuffer(const Buffer& src, const Buffer& dst, VkDeviceSize srcOffset, VkDeviceSize dstOffset, VkDeviceSize size)
{
    if(!m_recording || !src.IsValid() || !dst.IsValid() || size == 0 || srcOffset > src.GetSize()
       || size > src.GetSize() - srcOffset || dstOffset > dst.GetSize() || size > dst.GetSize() - dstOffset)
    {
        SPARK_LOG_ERROR("Invalid buffer copy request.");
        return Fail();
    }

    const VkBufferCopy copy{
        .srcOffset = srcOffset,
        .dstOffset = dstOffset,
        .size      = size,
    };
    vkCmdCopyBuffer(m_cmd, src.GetBuffer(), dst.GetBuffer(), 1, &copy);
    return true;
}

bool CommandBuffer::BufferBarrier(VkPipelineStageFlags srcStageMask,
                                  VkAccessFlags        srcAccessMask,
                                  VkPipelineStageFlags dstStageMask,
                                  VkAccessFlags        dstAccessMask,
                                  const Buffer&        buffer,
                                  VkDeviceSize         offset,
                                  VkDeviceSize         size)
{
    const VkDeviceSize rangeSize = size == VK_WHOLE_SIZE ? buffer.GetSize() - offset : size;
    if(!m_recording || !buffer.IsValid() || rangeSize == 0 || offset > buffer.GetSize() || rangeSize > buffer.GetSize() - offset)
    {
        SPARK_LOG_ERROR("Invalid buffer barrier request.");
        return Fail();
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
    return true;
}

}  // namespace spark::rhi