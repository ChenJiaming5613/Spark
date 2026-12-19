#pragma once
#include "render_graph_pass.h"
#include <memory>
#include <span>
#include <unordered_map>

namespace spark::render {
// Main thread only. Finish all GPU work before reset, destruction or changing output.
class RenderGraph
{
public:
    RenderGraph();
    ~RenderGraph();
    RenderGraph(const RenderGraph&)            = delete;
    RenderGraph& operator=(const RenderGraph&) = delete;
    // Borrow the implementation and immediately declare its resource dependencies.
    RenderGraphPass&   AddPass(std::string_view name, IPass& implementation);
    void               SetBackbufferSource(std::string_view name);
    [[nodiscard]] bool Compile(const BackbufferInfo& output);
    [[nodiscard]] bool Execute(rhi::Device& device);
    void               Reset();

    uint32_t GetCompiledPassCount() const;
    // Span is borrowed until recompile or reset.
    std::span<const std::string_view>  GetPassNames(uint32_t compiledPassIndex) const;
    std::optional<CompiledTextureInfo> GetCompiledTextureInfo(std::string_view name) const;

private:
    friend class RenderGraphPass;
    friend class RenderGraphContext;
    struct CompiledRenderGraphPass;
    struct CompiledRenderGraphTexture;
    struct Plan;
    struct Frame;
    bool                CanDeclare();
    void                Error(std::string_view name, std::string_view reason);
    RenderGraphTexture& Texture(std::string_view name);
    bool                ValidatePasses() const;
    bool                BuildExecutionOrder(std::vector<RenderGraphPass*>& order) const;
    bool                CompileTextures(Plan& plan, const std::vector<RenderGraphPass*>& order) const;
    bool                CompilePasses(Plan& plan, const std::vector<RenderGraphPass*>& order) const;
    bool                SetupAttachments(Frame& frame);
    bool                Record(Frame& frame, const rhi::ImageView& output, rhi::CommandBuffer& cmd);
    bool                Valid() const { return m_plan && !m_invalid && !m_failed; }
    std::vector<std::unique_ptr<RenderGraphPass>>        m_passes;
    std::vector<std::unique_ptr<RenderGraphTexture>>     m_textures;
    std::unordered_map<std::string, RenderGraphTexture*> m_byName;
    RenderGraphPass                                      m_invalidPass{*this, ""};
    RenderGraphTexture                                   m_invalidTexture{""};
    RenderGraphTexture*                                  m_root = nullptr;
    std::unique_ptr<Plan>                                m_plan;
    std::vector<Frame>                                   m_frames;
    rhi::Device*                                         m_device    = nullptr;
    uint64_t                                             m_lastFrame = UINT64_MAX;
    bool m_settingUp = false, m_frozen = false, m_invalid = false, m_executing = false, m_failed = false;
};
}  // namespace spark::render
