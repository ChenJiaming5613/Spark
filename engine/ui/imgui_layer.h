#pragma once

#include <memory>
#include "event/input_filter.h"

namespace spark::application {
class Application;
}

namespace spark::rhi {
class CommandBuffer;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::ui {

// Owns the ImGui context and reserves ImGuiIO::UserData for panel hit regions. Application and its device must outlive this layer.
class ImGuiLayer final : public event::InputFilter
{
public:
    ImGuiLayer();
    ~ImGuiLayer() override;
    ImGuiLayer(const ImGuiLayer&)            = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    // Headless succeeds without creating a context. Shutdown requires completed GPU work.
    [[nodiscard]] bool Init(application::Application& application, const rhi::RenderPassInfo& renderPass);
    void               Shutdown();
    void               NewFrame();
    void               Render(rhi::CommandBuffer& cmd);
    [[nodiscard]] bool IsInitialized() const { return m_backend != nullptr; }
    [[nodiscard]] bool UsesTouch() const;

    // Call between Begin and End for each interactive panel, before input dispatch.
    static void RegisterCurrentWindow();

    [[nodiscard]] bool CaptureKeyboard() const override;
    [[nodiscard]] bool CaptureMouse() const override;
    [[nodiscard]] bool CaptureMouseAt(math::vec2 position) const override;
    [[nodiscard]] bool CaptureTouch(uint64_t id, math::vec2 position) const override;

private:
    struct Backend;
    std::unique_ptr<Backend> m_backend;
};

}  // namespace spark::ui
