#pragma once

#include <array>
#include <volk.h>
#include "utils/intrusive.h"
#include "render_pass.h"

namespace spark::rhi {

class Buffer;
class Device;
class GraphicsPipeline;

enum class SwapchainRenderPassType
{
    ColorOnly
};

class CommandBuffer;
struct CommandBufferDeleter
{
    void operator()(CommandBuffer* cmd);
};

class CommandBuffer : public IntrusivePtrEnabled<CommandBuffer, CommandBufferDeleter, MultiThreadCounter>
{
public:
    bool Begin(VkCommandBufferUsageFlags flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT);
    bool End();

    bool BeginRenderPass(const RenderPassInfo& renderPassInfo, VkSubpassContents subPassContents = VK_SUBPASS_CONTENTS_INLINE);
    void EndRenderPass();

    bool BindGraphicsPipeline(const GraphicsPipeline& pipeline);
    bool BindVertexBuffer(uint32_t binding, const Buffer& buffer, VkDeviceSize offset);
    bool BindIndexBuffer(const Buffer& buffer, VkDeviceSize offset, VkIndexType indexType);

    bool SetViewportAndScissor(VkRect2D area);

    bool Draw(uint32_t vertexCount, uint32_t instanceCount = 1, uint32_t firstVertex = 0, uint32_t firstInstance = 0);
    bool DrawIndexed(uint32_t indexCount, uint32_t instanceCount = 1, uint32_t firstIndex = 0, int32_t vertexOffset = 0, uint32_t firstInstance = 0);

    bool CopyBuffer(const Buffer& src, const Buffer& dst, VkDeviceSize srcOffset, VkDeviceSize dstOffset, VkDeviceSize size);
    bool BufferBarrier(VkPipelineStageFlags srcStageMask,
                       VkAccessFlags        srcAccessMask,
                       VkPipelineStageFlags dstStageMask,
                       VkAccessFlags        dstAccessMask,
                       const Buffer&        buffer,
                       VkDeviceSize         offset,
                       VkDeviceSize         size);

    Device*                GetDevice() const { return m_device; }
    uint64_t               GetFrameId() const { return m_frameId; }
    bool                   IsRenderPassOpen() const { return m_renderPassOpen; }
    VkPipelineStageFlags   GetSwapchainStageFlags() const { return m_swapchainStageFlags; }
    const VkCommandBuffer& GetCommandBuffer() const { return m_cmd; }

private:
    friend class Device;
    friend class CommandPool;

    CommandBuffer(Device* device, VkCommandBuffer cmd);

    void SetFrameId(uint64_t frameId);
    void ResetPassState();
    bool Fail();

    Device*                 m_device                = nullptr;
    VkCommandBuffer         m_cmd                   = VK_NULL_HANDLE;
    uint64_t                m_frameId               = 0;
    VkPipelineStageFlags    m_swapchainStageFlags   = 0;
    bool                    m_renderPassOpen        = false;
    bool                    m_recording             = false;
    bool                    m_hasError              = false;
    const GraphicsPipeline* m_boundGraphicsPipeline = nullptr;
    VkFormat                m_colorAttachmentFormat = VK_FORMAT_UNDEFINED;
    VkRect2D                m_renderArea{};
    bool                    m_viewportScissorConfigured = false;
};

using CommandBufferHandle = IntrusivePtr<CommandBuffer>;

}  // namespace spark::rhi
