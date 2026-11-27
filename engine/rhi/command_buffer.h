#pragma once

#include <array>
#include <volk.h>
#include "utils/intrusive.h"
#include "render_pass.h"

namespace spark::rhi {

class Device;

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

    Device*              m_device              = nullptr;
    VkCommandBuffer      m_cmd                 = VK_NULL_HANDLE;
    uint64_t             m_frameId             = 0;
    VkPipelineStageFlags m_swapchainStageFlags = 0;
    bool                 m_renderPassOpen      = false;
    bool                 m_recording           = false;
};

using CommandBufferHandle = IntrusivePtr<CommandBuffer>;

}  // namespace spark::rhi
