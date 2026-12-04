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
    bool BeginRenderPass(const RenderPassInfo& renderPassInfo, VkSubpassContents subPassContents = VK_SUBPASS_CONTENTS_INLINE);
    void EndRenderPass();

private:
    friend class Device;
    Device*              m_device          = nullptr;
    VkCommandBuffer      m_cmd             = VK_NULL_HANDLE;
    uint64_t             m_frameSerial     = 0;
    VkPipelineStageFlags m_swapchainStages = 0;
    bool                 m_renderPassOpen  = false;
};

using CommandBufferHandle = IntrusivePtr<CommandBuffer>;

}  // namespace spark::rhi
