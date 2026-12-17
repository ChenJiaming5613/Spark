#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <volk.h>

#include "event/input_filter.h"
#include "ui/imgui_platform_sdl3.h"
#include "ui/imgui_renderer.h"

struct SDL_Window;
typedef union SDL_Event SDL_Event;

namespace spark::rhi {
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::ui {

// Logical-coordinate rectangle for an interactive panel. Touch-downs inside a
// registered region are owned by the UI; regions are refreshed each frame.
struct UiRect
{
    float minX = 0.F;
    float minY = 0.F;
    float maxX = 0.F;
    float maxY = 0.F;

    [[nodiscard]] bool Contains(glm::vec2 point) const;
};

// Single ImGui context. Unified NewFrame/Render/Shutdown, capture queries for
// InputFilter and per-frame hit regions for touch input. SDL3/Vulkan backends
// are private implementation details.
class ImGuiLayer final : public event::InputFilter
{
public:
    ImGuiLayer() = default;
    ~ImGuiLayer() override;
    ImGuiLayer(const ImGuiLayer&)            = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    [[nodiscard]] bool Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& backbufferPass, SDL_Window* window);

    void               ProcessEvent(const SDL_Event& event);
    void               NewFrame();
    void               Render(VkCommandBuffer cmd);
    void               Shutdown();
    [[nodiscard]] bool IsInitialized() const { return m_initialized; }

    // Replaced every frame after the panels are built; hidden panels simply
    // are not re-registered.
    void SetHitRegions(std::vector<UiRect> regions);

    // event::InputFilter
    [[nodiscard]] bool CaptureKeyboard() const override;
    [[nodiscard]] bool CaptureMouse() const override;
    [[nodiscard]] bool CaptureTouch(uint64_t id, glm::vec2 position) const override;

private:
    bool                m_initialized = false;
    ImGuiPlatformSDL3   m_platform;
    ImGuiRenderer       m_renderer;
    std::vector<UiRect> m_hitRegions;
};

}  // namespace spark::ui
