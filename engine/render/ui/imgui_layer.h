#pragma once

#include "input/input_filter.h"
#include "render/passes/imgui_pass.h"

namespace spark::rhi {
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {

class ImGuiPlatform;
class IPass;

// Owns exactly one ImGui context and an ImGuiPass. Borrows ImGuiPlatform,
// which must outlive this layer. No copy or move.
class ImGuiLayer final : public input::InputFilter
{
public:
    ImGuiLayer() = default;
    ~ImGuiLayer() override;
    ImGuiLayer(const ImGuiLayer&)            = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    [[nodiscard]] bool Init(rhi::Context& context, rhi::Device& device, ImGuiPlatform& platform, const rhi::RenderPassInfo& pass);
    void Shutdown();

    void NewFrame();
    void EndFrame();
    // Valid after Init until Shutdown. Reset graphs borrowing this pass first.
    IPass& GetPass();
    // Abandons an open frame without generating draw data. Used on error paths.
    void CancelFrame();

    [[nodiscard]] bool CaptureKeyboard() const override;
    [[nodiscard]] bool CaptureMouse() const override;
    [[nodiscard]] bool CaptureMouseAt(math::vec2 position) const override;
    [[nodiscard]] bool CaptureTouch(uint64_t id, math::vec2 position) const override;

private:
    ImGuiPlatform* m_platform = nullptr;
    ImGuiPass      m_pass;
    bool           m_frameOpen = false;
};

}  // namespace spark::render
