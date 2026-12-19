#pragma once
#include "render/render_graph/pass.h"

namespace spark::render {
class RenderSystem;
class ForwardLitPass final : public IPass
{
public:
    explicit ForwardLitPass(RenderSystem& system)
        : m_system(system)
    {
    }
    void Setup(RenderGraphPass& pass) override;
    bool Execute(RenderGraphContext& context) override;

private:
    RenderSystem& m_system;
};
}  // namespace spark::render
