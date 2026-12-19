#pragma once
namespace spark::render {
class RenderSystem;
class RenderGraphContext;
class ForwardLitPass
{
public:
    explicit ForwardLitPass(RenderSystem& system)
        : m_system(system)
    {
    }
    bool Execute(RenderGraphContext& context) const;

private:
    RenderSystem& m_system;
};
}  // namespace spark::render
