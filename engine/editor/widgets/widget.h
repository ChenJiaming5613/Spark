#pragma once

#include <imgui.h>
#include <string>
#include <string_view>

#include "math/math.h"

namespace spark::editor {

struct WidgetWindowConfig
{
    math::vec2       defaultSize{0.F, 0.F};        // Applied via ImGuiCond_FirstUseEver when both components > 0.
    math::vec2       defaultPosition{-1.F, -1.F};  // Applied via ImGuiCond_FirstUseEver when both components >= 0.
    ImGuiWindowFlags flags    = ImGuiWindowFlags_None;
    bool             closable = true;
};

// Base class for reusable editor ImGui panels/widgets.
// Subclasses implement DrawContent() once; callers choose standalone/docked window mode via Draw()
// or embedded mode via DrawContent() inside a TabBar, Child, or custom container.
class Widget
{
public:
    explicit Widget(std::string title, bool visible = true);
    virtual ~Widget() = default;

    Widget(const Widget&)            = delete;
    Widget& operator=(const Widget&) = delete;

    [[nodiscard]] std::string_view GetTitle() const { return m_title; }
    void                           SetTitle(std::string title);

    [[nodiscard]] bool IsVisible() const { return m_visible; }
    void               SetVisible(bool visible) { m_visible = visible; }
    void               ToggleVisible() { m_visible = !m_visible; }

    void SetWindowConfig(const WidgetWindowConfig& config) { m_windowConfig = config; }
    [[nodiscard]] const WidgetWindowConfig& GetWindowConfig() const { return m_windowConfig; }

    // Window mode: handles visibility, window config, and ImGui::Begin/End.
    void Draw();

    // Embedded mode: draws only the widget's inner controls without ImGui::Begin/End.
    virtual void DrawContent() = 0;

    // Return false for overlay widgets (e.g. HUD/joystick) that draw directly to a draw list without a window.
    [[nodiscard]] virtual bool UsesWindow() const { return true; }

protected:
    [[nodiscard]] virtual ImGuiWindowFlags GetDefaultWindowFlags() const { return ImGuiWindowFlags_None; }

private:
    std::string        m_title;
    bool               m_visible = true;
    WidgetWindowConfig m_windowConfig{};
};

}  // namespace spark::editor
