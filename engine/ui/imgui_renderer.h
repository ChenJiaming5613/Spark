#pragma once

#include <volk.h>

namespace spark::rhi {
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::ui {

// Owns the upstream ImGui Vulkan backend. Kept private to spark_ui: the Vulkan
// backend header and IMGUI_IMPL_VULKAN_USE_VOLK are implementation details.
class ImGuiRenderer
{
public:
    ImGuiRenderer() = default;
    ~ImGuiRenderer();
    ImGuiRenderer(const ImGuiRenderer&)            = delete;
    ImGuiRenderer& operator=(const ImGuiRenderer&) = delete;

    [[nodiscard]] bool Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& backbufferPass);
    void               NewFrame();
    void               Render(VkCommandBuffer cmd);
    void               Shutdown();
    [[nodiscard]] bool IsInitialized() const { return m_initialized; }

private:
    bool m_initialized = false;
};

}  // namespace spark::ui
