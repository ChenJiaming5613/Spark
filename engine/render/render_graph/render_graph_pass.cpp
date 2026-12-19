#include "render_graph.h"
#include "base/log.h"
#include <algorithm>
namespace spark::render {
void RenderGraph::Error(std::string_view name, std::string_view reason)
{
    SPARK_LOG_ERROR("RenderGraph '{}': {}", name, reason);
    m_invalid = true;
}
bool RenderGraph::CanDeclare()
{
    if(m_frozen)
        Error("declaration", "Reset required after compilation");
    return !m_invalid;
}
RenderGraphPass& RenderGraph::AddPass(std::string_view name, IPass& implementation)
{
    if(!CanDeclare())
        return m_invalidPass;
    if(m_settingUp)
    {
        Error(name, "Nested AddPass during Setup");
        return m_invalidPass;
    }
    if(name.empty() || std::any_of(m_passes.begin(), m_passes.end(), [&](auto& p) { return p->m_name == name; }))
    {
        Error(name, "Empty or duplicate pass name");
        return m_invalidPass;
    }
    auto& pass            = *m_passes.emplace_back(new RenderGraphPass(*this, name));
    pass.m_index          = static_cast<uint32_t>(m_passes.size() - 1);
    pass.m_implementation = &implementation;
    m_settingUp           = true;
    struct SetupScope
    {
        bool& active;
        ~SetupScope() { active = false; }
    } scope{m_settingUp};
    implementation.Setup(pass);
    return pass;
}
RenderGraphTexture& RenderGraph::Texture(std::string_view name)
{
    if(name.empty())
    {
        Error(name, "Empty texture name");
        return m_invalidTexture;
    }
    auto [it, added] = m_byName.try_emplace(std::string(name));
    if(added)
    {
        auto& texture   = *m_textures.emplace_back(new RenderGraphTexture(name));
        texture.m_index = static_cast<uint32_t>(m_textures.size() - 1);
        it->second      = &texture;
    }
    return *it->second;
}
void RenderGraph::SetBackbufferSource(std::string_view name)
{
    if(CanDeclare())
        m_root = &Texture(name);
}
RenderGraphTexture& RenderGraphPass::Output(std::string_view name, const RenderGraphTextureDesc& desc, bool depth)
{
    if(!m_graph.CanDeclare())
        return m_graph.m_invalidTexture;
    if(name.empty())
    {
        m_graph.Error(m_name, "Empty output name");
        return m_graph.m_invalidTexture;
    }
    auto& output = m_graph.Texture(name);
    auto& slot   = depth ? m_depth : m_color;
    if(slot || output.m_writer || (depth && m_depthInput))
    {
        m_graph.Error(name, "Duplicate output or conflicting depth declaration in " + m_name);
        return m_graph.m_invalidTexture;
    }
    slot            = &output;
    output.m_depth  = depth;
    output.m_writer = this;
    output.m_desc   = desc;
    return output;
}
RenderGraphTexture& RenderGraphPass::AddColorOutput(std::string_view name, const RenderGraphTextureDesc& desc, std::string_view input)
{
    auto& output = Output(name, desc, false);
    if(!input.empty() && !m_graph.m_invalid)
        m_colorInput = &m_graph.Texture(input);
    return output;
}
RenderGraphTexture& RenderGraphPass::SetDepthStencilOutput(std::string_view name, const RenderGraphTextureDesc& desc)
{
    return Output(name, desc, true);
}
RenderGraphTexture& RenderGraphPass::SetDepthStencilInput(std::string_view name)
{
    if(!m_graph.CanDeclare())
        return m_graph.m_invalidTexture;
    if(m_depth || m_depthInput)
    {
        m_graph.Error(m_name, "Duplicate depth attachment");
        return m_graph.m_invalidTexture;
    }
    m_depthInput = &m_graph.Texture(name);
    return *m_depthInput;
}
RenderGraphTexture& RenderGraphPass::AddTextureInput(std::string_view name)
{
    if(!m_graph.CanDeclare())
        return m_graph.m_invalidTexture;
    auto* texture = &m_graph.Texture(name);
    if(std::find(m_sampled.begin(), m_sampled.end(), texture) == m_sampled.end())
        m_sampled.push_back(texture);
    return *texture;
}
void RenderGraphPass::SetClearColor(uint32_t index, const VkClearColorValue& value)
{
    if(!m_graph.CanDeclare())
        return;
    if(index != 0)
        m_graph.Error(m_name, "Only color index 0 is supported");
    else
        m_clearColor = value;
}
void RenderGraphPass::SetClearDepthStencil(const VkClearDepthStencilValue& value)
{
    if(m_graph.CanDeclare())
        m_clearDepth = value;
}
}  // namespace spark::render
