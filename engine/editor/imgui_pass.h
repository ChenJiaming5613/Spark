#pragma once

#include <cstdint>
#include <vector>

#include "base/hash.h"
#include "render/render_graph/pass.h"

namespace spark::rhi {
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::editor {

// Owns the upstream ImGui Vulkan backend. Consumes the attachment info given
// at Init without retaining it; RenderGraph opens and closes the physical pass.
class ImGuiPass final : public render::IPass
{
public:
    ImGuiPass() = default;
    ~ImGuiPass() override;
    ImGuiPass(const ImGuiPass&)            = delete;
    ImGuiPass& operator=(const ImGuiPass&) = delete;

    [[nodiscard]] bool Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& pass);
    void               NewFrame();
    void               Setup(render::RenderGraphPass& pass) override;
    bool               Execute(render::RenderGraphContext& context) override;
    void               Shutdown();

    [[nodiscard]] bool IsInitialized() const { return m_initialized; }

private:
    std::vector<uint32_t> m_srgbVertSpirv;
    std::vector<uint32_t> m_srgbFragSpirv;
    Hash                  m_renderPassHash = 0;
    bool                  m_initialized    = false;
};

}  // namespace spark::editor
