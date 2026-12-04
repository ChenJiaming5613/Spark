#include "command_buffer.h"
#include "device.h"
#include "utils/log.h"

namespace spark::rhi {

void CommandBufferDeleter::operator()(CommandBuffer* cmd)
{
    delete cmd;
}

bool CommandBuffer::BeginRenderPass(const RenderPassInfo& info)
{
    if(!m_device || m_renderPassOpen || m_frameSerial != m_device->m_frameSerial || !m_device->m_acquireSemaphore
       || info.numColorAttachments != 1 || info.clearAttachments != 1 || info.loadAttachments != 0
       || info.storeAttachments != 1 || info.colorAttachments[0] != &m_device->GetSwapchainView())
    {
        SPARK_LOG_ERROR("Invalid command buffer or unsupported swapchain attachment description.");
        return false;
    }

    const auto extent = info.colorAttachments[0]->GetImage().GetExtent();
    if(info.renderArea.offset.x != 0 || info.renderArea.offset.y != 0 || info.renderArea.extent.width != extent.width
       || info.renderArea.extent.height != extent.height)
    {
        SPARK_LOG_ERROR("Swapchain clear requires the full render area.");
        return false;
    }

    const auto renderPass = m_device->RequestRenderPass(info);
    if(renderPass == VK_NULL_HANDLE)
        return false;
    const auto framebuffer = m_device->RequestFramebuffer(renderPass, info);
    if(framebuffer == VK_NULL_HANDLE)
        return false;

    VkClearValue clear{};
    clear.color = info.clearColor[0];
    VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    begin.renderPass      = renderPass;
    begin.framebuffer     = framebuffer;
    begin.renderArea      = info.renderArea;
    begin.clearValueCount = 1;
    begin.pClearValues    = &clear;
    vkCmdBeginRenderPass(m_cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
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