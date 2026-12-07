#include "graphics_pipeline.h"
#include "device.h"

#include <utility>

namespace spark::rhi {

GraphicsPipeline::GraphicsPipeline(Device* device, VkPipeline pipeline, GraphicsPipelineKey key)
    : m_device(device)
    , m_pipeline(pipeline)
    , m_key(std::move(key))
{
}

GraphicsPipeline::~GraphicsPipeline()
{
    if(m_pipeline != VK_NULL_HANDLE)
        vkDestroyPipeline(m_device->GetDevice(), m_pipeline, nullptr);
}

utils::Hash GraphicsPipeline::CalculateHash(const GraphicsPipelineKey& key)
{
    utils::Hasher hasher;
    hasher.Data(key.vertexSpirv.data(), key.vertexSpirv.size());
    hasher.U32(0);  // Separator between the two variable-length SPIR-V blobs.
    hasher.Data(key.fragmentSpirv.data(), key.fragmentSpirv.size());
    hasher.U32(static_cast<uint32_t>(key.vertexEntry.size()));
    hasher.Data(reinterpret_cast<const uint8_t*>(key.vertexEntry.data()), key.vertexEntry.size());
    hasher.U32(static_cast<uint32_t>(key.fragmentEntry.size()));
    hasher.Data(reinterpret_cast<const uint8_t*>(key.fragmentEntry.data()), key.fragmentEntry.size());
    hasher.U32(static_cast<uint32_t>(key.colorAttachmentFormat));
    hasher.U32(key.colorAttachmentCount);
    hasher.U32(static_cast<uint32_t>(key.topology));
    hasher.U32(key.cullMode);
    hasher.U32(static_cast<uint32_t>(key.frontFace));
    return hasher.GetHash();
}

bool GraphicsPipeline::Matches(const GraphicsPipelineKey& key) const
{
    return m_key.vertexSpirv == key.vertexSpirv && m_key.fragmentSpirv == key.fragmentSpirv
           && m_key.vertexEntry == key.vertexEntry && m_key.fragmentEntry == key.fragmentEntry
           && m_key.colorAttachmentFormat == key.colorAttachmentFormat && m_key.colorAttachmentCount == key.colorAttachmentCount
           && m_key.topology == key.topology && m_key.cullMode == key.cullMode && m_key.frontFace == key.frontFace;
}

}  // namespace spark::rhi
