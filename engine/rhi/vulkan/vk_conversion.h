#pragma once
#include "rhi.h"
#include <volk.h>

namespace spark::rhi::vk {

inline VkPipelineStageFlags ToVkStageFlags(StageFlags flags)
{
    VkPipelineStageFlags result = 0;
    const uint32_t value = static_cast<uint32_t>(flags);
    if(value & static_cast<uint32_t>(StageFlags::eTransfer))
    {
        result |= VK_PIPELINE_STAGE_TRANSFER_BIT;
    }
    if(value & static_cast<uint32_t>(StageFlags::eColorAttachment))
    {
        result |= VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    }
    return result;
}

inline VkImageLayout ToVkImageLayout(TextureLayout layout)
{
    switch(layout)
    {
        case TextureLayout::eUndefined:
            return VK_IMAGE_LAYOUT_UNDEFINED;
        case TextureLayout::eTransferDst:
            return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        case TextureLayout::ePresentSrc:
            return VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        case TextureLayout::eColorAttachment:
            return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    return VK_IMAGE_LAYOUT_UNDEFINED;
}

struct BarrierParams
{
    VkPipelineStageFlags srcStage;
    VkAccessFlags        srcAccess;
    VkPipelineStageFlags dstStage;
    VkAccessFlags        dstAccess;
};

inline BarrierParams GetBarrierParams(TextureLayout oldLayout, TextureLayout newLayout)
{
    if(oldLayout == TextureLayout::eUndefined && newLayout == TextureLayout::eTransferDst)
    {
        return {VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    }
    if(oldLayout == TextureLayout::eTransferDst && newLayout == TextureLayout::ePresentSrc)
    {
        return {VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0};
    }
    // Conservative fallback for unsupported transitions.
    return {VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT};
}

}  // namespace spark::rhi::vk
