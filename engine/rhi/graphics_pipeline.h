#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <volk.h>
#include "utils/hash.h"
#include "utils/intrusive.h"

namespace spark::rhi {

class Device;
class PipelineLayout;
struct RenderPassInfo;

struct GraphicsPipelineDesc
{
    std::span<const uint32_t> vertexSpirv;
    std::span<const uint32_t> fragmentSpirv;
    std::string_view          vertexEntry      = "main";
    std::string_view          fragmentEntry    = "main";
    VkPrimitiveTopology       topology         = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags           cullMode         = VK_CULL_MODE_NONE;
    VkFrontFace               frontFace        = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    bool                      depthTestEnable  = false;
    bool                      depthWriteEnable = false;
    VkCompareOp               depthCompareOp   = VK_COMPARE_OP_LESS;

    std::span<const VkVertexInputBindingDescription>   vertexBindings;
    std::span<const VkVertexInputAttributeDescription> vertexAttributes;
    const PipelineLayout*                              pipelineLayout = nullptr;
};

class GraphicsPipeline : public IntrusivePtrEnabled<GraphicsPipeline, std::default_delete<GraphicsPipeline>, MultiThreadCounter>
{
public:
    GraphicsPipeline(const GraphicsPipeline&)            = delete;
    GraphicsPipeline& operator=(const GraphicsPipeline&) = delete;
    GraphicsPipeline(GraphicsPipeline&&)                 = delete;
    GraphicsPipeline& operator=(GraphicsPipeline&&)      = delete;
    ~GraphicsPipeline();

    VkPipeline            GetPipeline() const { return m_pipeline; }
    Device*               GetDevice() const { return m_device; }
    VkFormat              GetColorAttachmentFormat() const { return m_colorAttachmentFormat; }
    VkFormat              GetDepthAttachmentFormat() const { return m_depthAttachmentFormat; }
    const PipelineLayout* GetPipelineLayout() const { return m_pipelineLayout; }

    static utils::Hash CalculateGraphicsPipelineHash(const RenderPassInfo& renderPassInfo, const GraphicsPipelineDesc& pipelineDesc);

private:
    friend class Device;

    GraphicsPipeline(Device&                     device,
                     VkPipeline                  pipeline,
                     const GraphicsPipelineDesc& pipelineDesc,
                     const RenderPassInfo&       renderPassInfo,
                     const PipelineLayout*       pipelineLayout);

    bool Matches(const GraphicsPipelineDesc& pipelineDesc, const RenderPassInfo& renderPassInfo, VkPipelineLayout layout) const;

    Device*               m_device               = nullptr;
    VkPipeline            m_pipeline             = VK_NULL_HANDLE;
    const PipelineLayout* m_pipelineLayout       = nullptr;
    VkPipelineLayout      m_pipelineLayoutHandle = VK_NULL_HANDLE;

    std::vector<uint32_t> m_vertexSpirv;
    std::vector<uint32_t> m_fragmentSpirv;
    std::string           m_vertexEntry;
    std::string           m_fragmentEntry;
    VkPrimitiveTopology   m_topology  = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags       m_cullMode  = VK_CULL_MODE_NONE;
    VkFrontFace           m_frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;

    std::vector<VkVertexInputBindingDescription>   m_vertexBindings;
    std::vector<VkVertexInputAttributeDescription> m_vertexAttributes;

    VkFormat              m_colorAttachmentFormat = VK_FORMAT_UNDEFINED;
    VkFormat              m_depthAttachmentFormat = VK_FORMAT_UNDEFINED;
    uint32_t              m_colorAttachmentCount  = 0;
    VkSampleCountFlagBits m_sampleCount           = VK_SAMPLE_COUNT_1_BIT;
    bool                  m_depthTestEnable       = false;
    bool                  m_depthWriteEnable      = false;
    VkCompareOp           m_depthCompareOp        = VK_COMPARE_OP_LESS;
};

using GraphicsPipelineHandle = IntrusivePtr<GraphicsPipeline>;

}  // namespace spark::rhi
