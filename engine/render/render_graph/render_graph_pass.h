#pragma once
#include "render_graph_context.h"
#include "pass.h"
#include <optional>
#include <vector>

namespace spark::render {
class RenderGraphPass
{
public:
    RenderGraphPass(const RenderGraphPass&)            = delete;
    RenderGraphPass& operator=(const RenderGraphPass&) = delete;
    RenderGraphTexture& AddColorOutput(std::string_view name, const RenderGraphTextureDesc& desc, std::string_view input = {});
    RenderGraphTexture& SetDepthStencilOutput(std::string_view name, const RenderGraphTextureDesc& desc);
    RenderGraphTexture& SetDepthStencilInput(std::string_view name);
    RenderGraphTexture& AddTextureInput(std::string_view name);
    void                SetClearColor(uint32_t index, const VkClearColorValue& value);
    void                SetClearDepthStencil(const VkClearDepthStencilValue& value);

private:
    friend class RenderGraph;
    friend class RenderGraphContext;
    RenderGraphPass(RenderGraph& graph, std::string_view name)
        : m_graph(graph)
        , m_name(name)
    {
    }
    RenderGraphTexture&              Output(std::string_view name, const RenderGraphTextureDesc& desc, bool depth);
    RenderGraph&                     m_graph;
    std::string                      m_name;
    uint32_t                         m_index      = UINT32_MAX;
    RenderGraphTexture*              m_color      = nullptr;
    RenderGraphTexture*              m_colorInput = nullptr;
    RenderGraphTexture*              m_depth      = nullptr;
    RenderGraphTexture*              m_depthInput = nullptr;
    std::vector<RenderGraphTexture*> m_sampled;
    std::optional<VkClearColorValue> m_clearColor;
    std::optional<VkClearDepthStencilValue> m_clearDepth;
    IPass*                                  m_implementation = nullptr;  // Non-owning. Null only on the invalid node.
};
}  // namespace spark::render
