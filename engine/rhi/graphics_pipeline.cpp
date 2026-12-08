#include "graphics_pipeline.h"
#include "device.h"

namespace spark::rhi {

utils::Hash GraphicsPipeline::CalculateGraphicsPipelineHash(const RenderPassInfo& renderPassInfo, const GraphicsPipelineInfo& pipelineInfo)
{
    utils::Hasher hasher;
    hasher.Data(pipelineInfo.vertexSpirv.data(), pipelineInfo.vertexSpirv.size());
    hasher.U32(0);  // Separator between the two variable-length SPIR-V blobs.
    hasher.Data(pipelineInfo.fragmentSpirv.data(), pipelineInfo.fragmentSpirv.size());
    hasher.U32(static_cast<uint32_t>(pipelineInfo.vertexEntry.size()));
    hasher.Data(reinterpret_cast<const uint8_t*>(pipelineInfo.vertexEntry.data()), pipelineInfo.vertexEntry.size());
    hasher.U32(static_cast<uint32_t>(pipelineInfo.fragmentEntry.size()));
    hasher.Data(reinterpret_cast<const uint8_t*>(pipelineInfo.fragmentEntry.data()), pipelineInfo.fragmentEntry.size());
    hasher.U32(static_cast<uint32_t>(pipelineInfo.topology));
    hasher.U32(pipelineInfo.cullMode);
    hasher.U32(static_cast<uint32_t>(pipelineInfo.frontFace));
    hasher.U32(static_cast<uint32_t>(pipelineInfo.vertexBindings.size()));
    for(const VkVertexInputBindingDescription& binding : pipelineInfo.vertexBindings)
    {
        hasher.U32(binding.binding);
        hasher.U32(binding.stride);
        hasher.U32(static_cast<uint32_t>(binding.inputRate));
    }
    hasher.U32(static_cast<uint32_t>(pipelineInfo.vertexAttributes.size()));
    for(const VkVertexInputAttributeDescription& attribute : pipelineInfo.vertexAttributes)
    {
        hasher.U32(attribute.location);
        hasher.U32(attribute.binding);
        hasher.U32(static_cast<uint32_t>(attribute.format));
        hasher.U32(attribute.offset);
    }
    // Clear values, render area, attachment pointers and load/store masks are frame or
    // Render Pass state; they must not affect graphics pipeline reuse.
    hasher.U32(static_cast<uint32_t>(renderPassInfo.colorAttachments[0]->GetImage().GetFormat()));
    hasher.U32(renderPassInfo.colorAttachmentCount);
    hasher.U32(static_cast<uint32_t>(VK_SAMPLE_COUNT_1_BIT));
    hasher.U32(renderPassInfo.depthStencilAttachment != nullptr ? 1U : 0U);
    return hasher.GetHash();
}

GraphicsPipeline::GraphicsPipeline(Device* device, VkPipeline pipeline, VkFormat colorAttachmentFormat, const PipelineLayout* pipelineLayout)
    : m_device(device)
    , m_pipeline(pipeline)
    , m_colorAttachmentFormat(colorAttachmentFormat)
    , m_pipelineLayout(pipelineLayout)
{
}

GraphicsPipeline::~GraphicsPipeline()
{
    if(m_pipeline != VK_NULL_HANDLE)
        vkDestroyPipeline(m_device->GetDevice(), m_pipeline, nullptr);
}

}  // namespace spark::rhi
