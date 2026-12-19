#pragma once
#include "render_graph_texture.h"
namespace spark::rhi {
class Device;
class ImageView;
class CommandBuffer;
struct RenderPassInfo;
}  // namespace spark::rhi
namespace spark::render {
// Borrowed for one IPass::Execute call. Only sampled inputs can be resolved.
class RenderGraphContext
{
public:
    RenderGraphContext(const RenderGraphContext&)                   = delete;
    RenderGraphContext&        operator=(const RenderGraphContext&) = delete;
    rhi::Device&               GetDevice() const { return m_device; }
    rhi::CommandBuffer&        GetCommandBuffer() const { return m_cmd; }
    const rhi::RenderPassInfo& GetRenderPassInfo() const { return m_info; }
    const rhi::ImageView&      GetTexture(const RenderGraphTexture& texture) const;

private:
    friend class RenderGraph;
    RenderGraphContext(rhi::Device& device, rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& info, const RenderGraphPass& pass)
        : m_device(device)
        , m_cmd(cmd)
        , m_info(info)
        , m_pass(pass)
    {
    }
    rhi::Device&               m_device;
    rhi::CommandBuffer&        m_cmd;
    const rhi::RenderPassInfo& m_info;
    const RenderGraphPass&     m_pass;
};
}  // namespace spark::render
