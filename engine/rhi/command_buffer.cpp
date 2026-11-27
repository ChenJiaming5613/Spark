#include "command_buffer.h"
#include "device.h"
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

bool CommandBuffer::Begin(VkCommandBufferUsageFlags flags)
{
    if(m_device == nullptr || m_cmd == VK_NULL_HANDLE || m_recording)
    {
        SPARK_LOG_ERROR("Invalid command buffer state for begin.");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    beginInfo.flags       = flags;
    const VkResult result = vkBeginCommandBuffer(m_cmd, &beginInfo);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkBeginCommandBuffer failed ({})", static_cast<int>(result));
        return false;
    }

    m_recording = true;
    return true;
}

bool CommandBuffer::End()
{
    if(!m_recording || m_renderPassOpen)
    {
        SPARK_LOG_ERROR("Invalid command buffer state for end.");
        return false;
    }

    const VkResult result = vkEndCommandBuffer(m_cmd);
    if(result != VK_SUCCESS)
    {
        SPARK_LOG_ERROR("vkEndCommandBuffer failed ({})", static_cast<int>(result));
        return false;
    }

    m_recording = false;
    return true;
}

bool CommandBuffer::BeginRenderPass(const RenderPassInfo& renderPassInfo, VkSubpassContents subPassContents)
{
    if(m_device == nullptr || m_renderPassOpen || m_frameId != m_device->GetFrameId() || !m_device->HasActiveSwapchainFrame())
    {
        SPARK_LOG_ERROR("Invalid command buffer or missing swapchain synchronization.");
        return false;
    }

    const uint32_t colorCount = renderPassInfo.colorAttachmentCount;
    if(colorCount == 0 || colorCount > MaxColorAttachmentCount)
    {
        SPARK_LOG_ERROR("Invalid color attachment count.");
        return false;
    }

    const uint32_t validColorMask = colorCount == 32 ? UINT32_MAX : ((1U << colorCount) - 1U);
    if((renderPassInfo.colorAttachmentClearMask & renderPassInfo.colorAttachmentLoadMask) != 0
       || ((renderPassInfo.colorAttachmentClearMask | renderPassInfo.colorAttachmentLoadMask | renderPassInfo.colorAttachmentStoreMask)
           & ~validColorMask)
              != 0)
    {
        SPARK_LOG_ERROR("Invalid color attachment ops.");
        return false;
    }

    bool hasSwapchainAttachment = false;
    for(uint32_t i = 0; i < colorCount; ++i)
    {
        if(renderPassInfo.colorAttachments[i] == nullptr)
        {
            SPARK_LOG_ERROR("Null color attachment.");
            return false;
        }
        hasSwapchainAttachment =
            hasSwapchainAttachment || renderPassInfo.colorAttachments[i] == &m_device->GetSwapchainImageView();
    }
    if(!hasSwapchainAttachment)
    {
        SPARK_LOG_ERROR("Render pass does not target the current swapchain image.");
        return false;
    }

    const auto flags = renderPassInfo.depthStencilOps;
    const auto hasOp = [flags](RenderPassDepthStencilOps op) { return (flags & static_cast<uint32_t>(op)) != 0; };
    if(hasOp(RenderPassDepthStencilOps::Clear) && hasOp(RenderPassDepthStencilOps::Load))
    {
        SPARK_LOG_ERROR("Invalid depth/stencil render pass ops.");
        return false;
    }

    const auto extent = m_device->GetSwapchainImageView().GetImage().GetExtent();
    for(uint32_t i = 0; i < colorCount; ++i)
    {
        const auto attachmentExtent = renderPassInfo.colorAttachments[i]->GetImage().GetExtent();
        if(attachmentExtent.width != extent.width || attachmentExtent.height != extent.height)
        {
            SPARK_LOG_ERROR("Color attachment extent does not match the swapchain.");
            return false;
        }
    }
    if(renderPassInfo.renderArea.offset.x != 0 || renderPassInfo.renderArea.offset.y != 0
       || renderPassInfo.renderArea.extent.width != extent.width || renderPassInfo.renderArea.extent.height != extent.height)
    {
        SPARK_LOG_ERROR("Swapchain clear requires the full render area.");
        return false;
    }

    const RenderPass& renderPass = m_device->RequestRenderPass(renderPassInfo);
    if(renderPass.GetRenderPass() == VK_NULL_HANDLE)
        return false;
    const Framebuffer& framebuffer = m_device->RequestFramebuffer(renderPassInfo);
    if(framebuffer.GetFramebuffer() == VK_NULL_HANDLE)
        return false;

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
    m_swapchainStageFlags |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    return true;
}

void CommandBuffer::EndRenderPass()
{
    SPARK_ASSERT(m_renderPassOpen);
    vkCmdEndRenderPass(m_cmd);
    m_renderPassOpen = false;
}

}  // namespace spark::rhi