#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <volk.h>
#include "utils/hash.h"

namespace spark::rhi {

class Device;

struct GraphicsPipelineInfo
{
    std::span<const uint32_t> vertexSpirv;
    std::span<const uint32_t> fragmentSpirv;
    std::string_view          vertexEntry   = "main";
    std::string_view          fragmentEntry = "main";
    VkPrimitiveTopology       topology      = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags           cullMode      = VK_CULL_MODE_NONE;
    VkFrontFace               frontFace     = VK_FRONT_FACE_COUNTER_CLOCKWISE;
};

struct GraphicsPipelineKey
{
    std::vector<uint32_t> vertexSpirv;
    std::vector<uint32_t> fragmentSpirv;
    std::string           vertexEntry           = "main";
    std::string           fragmentEntry         = "main";
    VkFormat              colorAttachmentFormat = VK_FORMAT_UNDEFINED;
    uint32_t              colorAttachmentCount  = 0;
    VkPrimitiveTopology   topology              = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags       cullMode              = VK_CULL_MODE_NONE;
    VkFrontFace           frontFace             = VK_FRONT_FACE_COUNTER_CLOCKWISE;
};

class GraphicsPipeline
{
public:
    GraphicsPipeline(const GraphicsPipeline&)            = delete;
    GraphicsPipeline& operator=(const GraphicsPipeline&) = delete;
    GraphicsPipeline(GraphicsPipeline&&)                 = delete;
    GraphicsPipeline& operator=(GraphicsPipeline&&)      = delete;
    ~GraphicsPipeline();

    static utils::Hash CalculateHash(const GraphicsPipelineKey& key);

    VkPipeline GetPipeline() const { return m_pipeline; }
    Device*    GetDevice() const { return m_device; }
    VkFormat   GetColorAttachmentFormat() const { return m_key.colorAttachmentFormat; }
    bool       Matches(const GraphicsPipelineKey& key) const;

private:
    friend class Device;

    GraphicsPipeline(Device* device, VkPipeline pipeline, GraphicsPipelineKey key);

    Device*             m_device   = nullptr;
    VkPipeline          m_pipeline = VK_NULL_HANDLE;
    GraphicsPipelineKey m_key;
};

}  // namespace spark::rhi
