#include "graphics_pipeline.h"
#include <algorithm>
#include <string_view>
#include "device.h"
#include "descriptor_set.h"

namespace spark::rhi {

namespace {

template <typename T>
bool EqualData(const std::vector<T>& owned, std::span<const T> input)
{
    return owned.size() == input.size() && std::equal(owned.begin(), owned.end(), input.begin());
}

VkFormat GetPassColorFormat(const RenderPassInfo& info)
{
    return info.colorAttachmentCount ? info.colorAttachments[0]->GetImage().GetFormat() : VK_FORMAT_UNDEFINED;
}

VkFormat GetPassDepthFormat(const RenderPassInfo& renderPassInfo)
{
    return renderPassInfo.depthStencilAttachment != nullptr ? renderPassInfo.depthStencilAttachment->GetImage().GetFormat() :
                                                              VK_FORMAT_UNDEFINED;
}

VkCompareOp NormalizeDepthCompare(const GraphicsPipelineDesc& pipelineDesc)
{
    return pipelineDesc.depthTestEnable ? pipelineDesc.depthCompareOp : VK_COMPARE_OP_LESS;
}

}  // namespace

Hash GraphicsPipeline::CalculateGraphicsPipelineHash(const RenderPassInfo& renderPassInfo, const GraphicsPipelineDesc& pipelineDesc)
{
    Hasher hasher;
    hasher.Data(pipelineDesc.vertexSpirv.data(), pipelineDesc.vertexSpirv.size());
    hasher.U32(0);  // Separator between the two variable-length SPIR-V blobs.
    hasher.Data(pipelineDesc.fragmentSpirv.data(), pipelineDesc.fragmentSpirv.size());
    hasher.U32(static_cast<uint32_t>(pipelineDesc.vertexEntry.size()));
    hasher.Data(reinterpret_cast<const uint8_t*>(pipelineDesc.vertexEntry.data()), pipelineDesc.vertexEntry.size());
    hasher.U32(static_cast<uint32_t>(pipelineDesc.fragmentEntry.size()));
    hasher.Data(reinterpret_cast<const uint8_t*>(pipelineDesc.fragmentEntry.data()), pipelineDesc.fragmentEntry.size());
    hasher.U32(static_cast<uint32_t>(pipelineDesc.topology));
    hasher.U32(pipelineDesc.cullMode);
    hasher.U32(static_cast<uint32_t>(pipelineDesc.frontFace));
    hasher.U32(static_cast<uint32_t>(pipelineDesc.vertexBindings.size()));
    for(const VkVertexInputBindingDescription& binding : pipelineDesc.vertexBindings)
    {
        hasher.U32(binding.binding);
        hasher.U32(binding.stride);
        hasher.U32(static_cast<uint32_t>(binding.inputRate));
    }
    hasher.U32(static_cast<uint32_t>(pipelineDesc.vertexAttributes.size()));
    for(const VkVertexInputAttributeDescription& attribute : pipelineDesc.vertexAttributes)
    {
        hasher.U32(attribute.location);
        hasher.U32(attribute.binding);
        hasher.U32(static_cast<uint32_t>(attribute.format));
        hasher.U32(attribute.offset);
    }
    // Clear values, render area, attachment pointers and load/store masks are frame or
    // Render Pass state; they must not affect graphics pipeline reuse.
    hasher.U32(static_cast<uint32_t>(GetPassColorFormat(renderPassInfo)));
    hasher.U32(renderPassInfo.colorAttachmentCount);
    hasher.U32(static_cast<uint32_t>(VK_SAMPLE_COUNT_1_BIT));
    hasher.U32(static_cast<uint32_t>(GetPassDepthFormat(renderPassInfo)));
    hasher.U32(pipelineDesc.depthTestEnable ? 1U : 0U);
    hasher.U32(pipelineDesc.depthWriteEnable ? 1U : 0U);
    hasher.U32(static_cast<uint32_t>(NormalizeDepthCompare(pipelineDesc)));
    return hasher.GetHash();
}

GraphicsPipeline::GraphicsPipeline(Device&                     device,
                                   VkPipeline                  pipeline,
                                   const GraphicsPipelineDesc& pipelineDesc,
                                   const RenderPassInfo&       renderPassInfo,
                                   const PipelineLayout*       pipelineLayout)
    : m_device(&device)
    , m_pipeline(pipeline)
    , m_pipelineLayout(pipelineLayout)
    , m_pipelineLayoutHandle(pipelineLayout->GetLayout())
    , m_vertexSpirv(pipelineDesc.vertexSpirv.begin(), pipelineDesc.vertexSpirv.end())
    , m_fragmentSpirv(pipelineDesc.fragmentSpirv.begin(), pipelineDesc.fragmentSpirv.end())
    , m_vertexEntry(pipelineDesc.vertexEntry)
    , m_fragmentEntry(pipelineDesc.fragmentEntry)
    , m_topology(pipelineDesc.topology)
    , m_cullMode(pipelineDesc.cullMode)
    , m_frontFace(pipelineDesc.frontFace)
    , m_vertexBindings(pipelineDesc.vertexBindings.begin(), pipelineDesc.vertexBindings.end())
    , m_vertexAttributes(pipelineDesc.vertexAttributes.begin(), pipelineDesc.vertexAttributes.end())
    , m_colorAttachmentFormat(GetPassColorFormat(renderPassInfo))
    , m_depthAttachmentFormat(GetPassDepthFormat(renderPassInfo))
    , m_colorAttachmentCount(renderPassInfo.colorAttachmentCount)
    , m_depthTestEnable(pipelineDesc.depthTestEnable)
    , m_depthWriteEnable(pipelineDesc.depthWriteEnable)
    , m_depthCompareOp(NormalizeDepthCompare(pipelineDesc))
{
}

bool GraphicsPipeline::Matches(const GraphicsPipelineDesc& pipelineDesc, const RenderPassInfo& renderPassInfo, VkPipelineLayout layout) const
{
    if(m_pipelineLayoutHandle != layout || m_topology != pipelineDesc.topology || m_cullMode != pipelineDesc.cullMode
       || m_frontFace != pipelineDesc.frontFace || std::string_view(m_vertexEntry) != pipelineDesc.vertexEntry
       || std::string_view(m_fragmentEntry) != pipelineDesc.fragmentEntry
       || m_colorAttachmentFormat != GetPassColorFormat(renderPassInfo)
       || m_colorAttachmentCount != renderPassInfo.colorAttachmentCount || m_sampleCount != VK_SAMPLE_COUNT_1_BIT
       || m_depthAttachmentFormat != GetPassDepthFormat(renderPassInfo) || m_depthTestEnable != pipelineDesc.depthTestEnable
       || m_depthWriteEnable != pipelineDesc.depthWriteEnable || m_depthCompareOp != NormalizeDepthCompare(pipelineDesc))
        return false;

    if(!EqualData(m_vertexSpirv, pipelineDesc.vertexSpirv) || !EqualData(m_fragmentSpirv, pipelineDesc.fragmentSpirv)
       || m_vertexBindings.size() != pipelineDesc.vertexBindings.size()
       || m_vertexAttributes.size() != pipelineDesc.vertexAttributes.size())
        return false;

    for(size_t index = 0; index < m_vertexBindings.size(); ++index)
    {
        const VkVertexInputBindingDescription& owned = m_vertexBindings[index];
        const VkVertexInputBindingDescription& input = pipelineDesc.vertexBindings[index];
        if(owned.binding != input.binding || owned.stride != input.stride || owned.inputRate != input.inputRate)
            return false;
    }
    for(size_t index = 0; index < m_vertexAttributes.size(); ++index)
    {
        const VkVertexInputAttributeDescription& owned = m_vertexAttributes[index];
        const VkVertexInputAttributeDescription& input = pipelineDesc.vertexAttributes[index];
        if(owned.location != input.location || owned.binding != input.binding || owned.format != input.format
           || owned.offset != input.offset)
            return false;
    }
    return true;
}

GraphicsPipeline::~GraphicsPipeline()
{
    if(m_pipeline != VK_NULL_HANDLE)
        vkDestroyPipeline(m_device->GetDevice(), m_pipeline, nullptr);
}

}  // namespace spark::rhi
