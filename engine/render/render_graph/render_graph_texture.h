#pragma once
#include "render_graph_types.h"
#include <string>
#include <string_view>

namespace spark::render {
class RenderGraph;
class RenderGraphPass;
class RenderGraphTexture
{
public:
    std::string_view GetName() const { return m_name; }
    RenderGraphTexture(const RenderGraphTexture&)            = delete;
    RenderGraphTexture& operator=(const RenderGraphTexture&) = delete;

private:
    friend class RenderGraph;
    friend class RenderGraphPass;
    friend class RenderGraphContext;
    explicit RenderGraphTexture(std::string_view name)
        : m_name(name)
    {
    }
    std::string            m_name;
    uint32_t               m_index  = UINT32_MAX;
    RenderGraphPass*       m_writer = nullptr;
    RenderGraphTextureDesc m_desc;
    bool                   m_depth = false;
};
}  // namespace spark::render
