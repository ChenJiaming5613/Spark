#pragma once

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace spark::editor {

class Widget;

enum class WidgetLayoutMode
{
    Docked,      // Desktop editor: main menu bar + passthrough DockSpace + dockable panels.
    Standalone,  // Desktop floating: main menu bar + independent floating windows.
    Tabbed,      // Compact/touch: windowed widgets grouped inside a collapsible Tools tab window.
};

// Lightweight non-owning registry that provides a single unified Draw() entry point
// with a built-in toolbar/DockSpace/tab container widget.
// Callers own the registered Widget instances and must keep them alive until Unregister() or Clear().
class WidgetManager
{
public:
    WidgetManager();
    ~WidgetManager();
    WidgetManager(const WidgetManager&)            = delete;
    WidgetManager& operator=(const WidgetManager&) = delete;

    void Register(Widget& widget);
    void Unregister(Widget& widget);
    void Clear();

    [[nodiscard]] std::span<Widget* const> GetWidgets() const { return m_widgets; }

    void                           SetLayoutMode(WidgetLayoutMode mode) { m_layoutMode = mode; }
    [[nodiscard]] WidgetLayoutMode GetLayoutMode() const { return m_layoutMode; }

    // Queues a layout mode change requested from UI (e.g. menu bar) to be applied at a safe frame boundary.
    void RequestLayoutMode(WidgetLayoutMode mode) { m_requestedLayoutMode = mode; }
    [[nodiscard]] std::optional<WidgetLayoutMode> ConsumeRequestedLayoutMode();

    void               SetToolbarVisible(bool visible);
    [[nodiscard]] bool IsToolbarVisible() const;

    // Requests rebuilding the default DockSpace split layout on the next Docked Draw().
    void RequestResetLayout() { m_resetLayoutRequested = true; }

    // Unified draw entry point: renders the built-in toolbar/DockSpace/tab container and all registered widgets.
    void Draw();

    void DrawVisibilityMenuItems();
    void DrawVisibilityCheckboxes();

private:
    class ToolbarWidget;

    std::vector<Widget*>            m_widgets;
    std::unique_ptr<ToolbarWidget>  m_toolbar;
    WidgetLayoutMode                m_layoutMode = WidgetLayoutMode::Standalone;
    std::optional<WidgetLayoutMode> m_requestedLayoutMode;
    bool                            m_resetLayoutRequested = false;
};

}  // namespace spark::editor
