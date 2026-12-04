#include "command_buffer.h"
#include "device.h"
#include "utils/log.h"

namespace spark::rhi {

void CommandBufferDeleter::operator()(CommandBuffer* cmd)
{
    delete cmd;
}

bool CommandBuffer::BeginRenderPass(const RenderPassInfo& renderPassInfo, VkSubpassContents subPassContents)
{
    if(m_device == nullptr || m_renderPassOpen || m_frameSerial != m_device->m_frameSerial || !m_device->m_acquireSemaphore
       || renderPassInfo.numColorAttachments != 1 || renderPassInfo.clearAttachments != 1 || renderPassInfo.loadAttachments != 0
       || renderPassInfo.storeAttachments != 1 || renderPassInfo.colorAttachments[0] != &m_device->GetSwapchainView())
    {
        SPARK_LOG_ERROR("Invalid command buffer or unsupported swapchain attachment description.");
        return false;
    }

    const auto extent = renderPassInfo.colorAttachments[0]->GetImage().GetExtent();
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

    VkClearValue clearValue{};
    clearValue.color = renderPassInfo.clearColor[0];
    VkRenderPassBeginInfo renderPassBeginInfo{.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    renderPassBeginInfo.renderPass      = renderPass.GetRenderPass();
    renderPassBeginInfo.framebuffer     = framebuffer.GetFramebuffer();
    renderPassBeginInfo.renderArea      = renderPassInfo.renderArea;
    renderPassBeginInfo.clearValueCount = 1;
    renderPassBeginInfo.pClearValues    = &clearValue;
    vkCmdBeginRenderPass(m_cmd, &renderPassBeginInfo, subPassContents);
    m_renderPassOpen = true;
    m_swapchainStages |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    return true;
}

void CommandBuffer::EndRenderPass()
{
    SPARK_ASSERT(m_renderPassOpen);
    vkCmdEndRenderPass(m_cmd);
    m_renderPassOpen = false;
}

}  // namespace spark::rhi