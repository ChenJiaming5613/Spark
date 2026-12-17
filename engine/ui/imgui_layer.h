#pragma once

#include <volk.h>

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace spark::rhi {
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::ui {

// Thin wrapper around the upstream ImGui SDL3 platform backend and Vulkan renderer backend.
// The caller owns the frame, render pass and command buffer; this class only manages ImGui state.
class ImGuiLayer
{
public:
    ImGuiLayer() = default;
    ~ImGuiLayer();
    ImGuiLayer(const ImGuiLayer&)            = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    [[nodiscard]] bool Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& backbufferPass, SDL_Window* window);
    void ProcessEvent(const SDL_Event& event);
    void NewFrame();
    void Render(VkCommandBuffer cmd);
    void Shutdown();

    [[nodiscard]] bool IsInitialized() const { return m_initialized; }
    [[nodiscard]] bool WantsKeyboard() const;
    [[nodiscard]] bool WantsMouse() const;

private:
    bool m_initialized = false;
};

}  // namespace spark::ui
