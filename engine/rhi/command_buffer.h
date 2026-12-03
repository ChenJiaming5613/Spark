#pragma once

#include <array>
#include <volk.h>
#include "utils/intrusive.h"

namespace spark::rhi {

class Device;
class ImageView;

enum class SwapchainRenderPassType
{
    ColorOnly
};

struct RenderPassInfo
{
    std::array<const ImageView*, 1>  colorAttachments{};
    uint32_t                         numColorAttachments = 0;
    uint32_t                         clearAttachments    = 0;
    uint32_t                         loadAttachments     = 0;
    uint32_t                         storeAttachments    = 0;
    VkRect2D                         renderArea{};
    std::array<VkClearColorValue, 1> clearColor{};
};

class CommandBuffer;
struct CommandBufferDeleter
{
    void operator()(CommandBuffer* cmd);
};

class CommandBuffer : public IntrusivePtrEnabled<CommandBuffer, CommandBufferDeleter, MultiThreadCounter>
{
public:
    bool BeginRenderPass(const RenderPassInfo& info);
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
