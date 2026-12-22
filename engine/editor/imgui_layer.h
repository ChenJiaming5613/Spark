#pragma once

#include <functional>

#include "base/hash.h"
#include "editor/imgui_pass.h"
#include "input/input_filter.h"

namespace spark::rhi {
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {
class IPass;
}

namespace spark::editor {

class ImGuiPlatform;

struct ImGuiLayerConfig
{
    bool enableDocking = false;
};

// Owns exactly one ImGui context and an ImGuiPass. Borrows ImGuiPlatform,
// which must outlive this layer. No copy or move.
class ImGuiLayer final : public input::InputFilter
{
public:
    ImGuiLayer() = default;
    ~ImGuiLayer() override;
    ImGuiLayer(const ImGuiLayer&)            = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    [[nodiscard]] bool Init(rhi::Context&              context,
                            rhi::Device&               device,
                            ImGuiPlatform&             platform,
                            const rhi::RenderPassInfo& pass,
                            const ImGuiLayerConfig&    config = {});
    void               Shutdown();

    // Ensures the ImGui Vulkan pipeline matches the current backbuffer render pass.
    // If incompatible, invokes onBeforeRecreate (caller should WaitIdle and reset RenderGraph),
    // then tears down and reinitializes the layer with the new render pass.
    [[nodiscard]] bool EnsureRenderPass(rhi::Context&                context,
                                        rhi::Device&                 device,
                                        const rhi::RenderPassInfo&   pass,
                                        const std::function<void()>& onBeforeRecreate);

    [[nodiscard]] bool IsInitialized() const { return m_platform != nullptr; }
    [[nodiscard]] bool IsFrameOpen() const { return m_frameOpen; }
    [[nodiscard]] bool IsDockingEnabled() const { return m_config.enableDocking; }

    void NewFrame();
    void EndFrame();
    // Valid after Init until Shutdown. Reset graphs borrowing this pass first.
    render::IPass& GetPass();
    // Abandons an open frame without generating draw data. Used on error paths.
    void CancelFrame();

    [[nodiscard]] bool CaptureKeyboard() const override;
    [[nodiscard]] bool CaptureMouse() const override;
    [[nodiscard]] bool CaptureMouseAt(math::vec2 position) const override;
    [[nodiscard]] bool CaptureTouch(uint64_t id, math::vec2 position) const override;

private:
    ImGuiPlatform*   m_platform = nullptr;
    ImGuiPass        m_pass;
    ImGuiLayerConfig m_config{};
    Hash             m_renderPassHash = 0;
    bool             m_frameOpen      = false;
};

}  // namespace spark::editor
