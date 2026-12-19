#pragma once

namespace spark::render {

class RenderGraphPass;
class RenderGraphContext;

// The graph borrows this object from AddPass until Reset or destruction.
// Setup runs once per registration. Execute runs only for live nodes.
class IPass
{
public:
    virtual ~IPass()                                                = default;
    virtual void               Setup(RenderGraphPass& pass)         = 0;
    [[nodiscard]] virtual bool Execute(RenderGraphContext& context) = 0;
};

}  // namespace spark::render
