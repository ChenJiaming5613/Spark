#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <volk.h>
#include "utils/hash.h"

namespace spark::rhi {

class Device;
class PipelineLayout;
struct RenderPassInfo;

struct GraphicsPipelineInfo
{
    std::span<const uint32_t> vertexSpirv;
    std::span<const uint32_t> fragmentSpirv;
    std::string_view          vertexEntry   = "main";
    std::string_view          fragmentEntry = "main";
    VkPrimitiveTopology       topology      = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags           cullMode      = VK_CULL_MODE_NONE;
    VkFrontFace               frontFace     = VK_FRONT_FACE_COUNTER_CLOCKWISE;

    std::span<const VkVertexInputBindingDescription>   vertexBindings;
    std::span<const VkVertexInputAttributeDescription> vertexAttributes;
    const PipelineLayout*                              pipelineLayout = nullptr;
};

class GraphicsPipeline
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
    const PipelineLayout* GetPipelineLayout() const { return m_pipelineLayout; }

    static utils::Hash CalculateGraphicsPipelineHash(const RenderPassInfo& renderPassInfo, const GraphicsPipelineInfo& pipelineInfo);

private:
    friend class Device;

    GraphicsPipeline(Device* device, VkPipeline pipeline, VkFormat colorAttachmentFormat, const PipelineLayout* pipelineLayout);

    Device*               m_device                = nullptr;
    VkPipeline            m_pipeline              = VK_NULL_HANDLE;
    VkFormat              m_colorAttachmentFormat = VK_FORMAT_UNDEFINED;
    const PipelineLayout* m_pipelineLayout        = nullptr;
};

}  // namespace spark::rhi
