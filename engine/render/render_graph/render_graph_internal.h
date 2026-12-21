#pragma once
#include "render_graph.h"
#include "rhi/image.h"
namespace spark::render {
struct RenderGraph::CompiledRenderGraphTexture
{
    rhi::ImageCreateInfo image{};
    uint32_t             lastUse = 0;
};
struct RenderGraph::CompiledRenderGraphPass
{
    std::vector<RenderGraphPass*> nodes;
    std::vector<std::string_view> names;
    uint32_t                      color = UINT32_MAX, depth = UINT32_MAX;
    bool                          loadColor = false, loadDepth = false, storeColor = false, storeDepth = false;
    std::vector<uint32_t>         sampled;
};
struct RenderGraph::Plan
{
    BackbufferInfo                          output;
    std::vector<CompiledRenderGraphTexture> textures;
    std::vector<CompiledRenderGraphPass>    passes;
    std::vector<uint32_t>                   mapping;
    uint32_t                                backbuffer = UINT32_MAX;
    uint32_t Index(const RenderGraphTexture* texture) const { return texture ? mapping[texture->m_index] : UINT32_MAX; }
};
struct RenderGraph::Frame
{
    struct TextureState
    {
        VkImageLayout        layout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkPipelineStageFlags stages = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        VkAccessFlags        access = 0;
    };
    std::vector<rhi::ImageHandle> images;
    std::vector<TextureState>     states, pendingStates;
};
}  // namespace spark::render
