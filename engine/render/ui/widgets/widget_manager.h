#pragma once

#include <memory>
#include <span>
#include <vector>

namespace spark::ui {

class Widget;

enum class WidgetLayoutMode
{
    Standalone,  // Desktop: top toolbar menu + independent windows for windowed widgets.
    Tabbed,      // Compact/touch: windowed widgets grouped inside a collapsible Tools tab window.
};

// Lightweight non-owning registry that provides a single unified Draw() entry point
// with a built-in toolbar/container widget.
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

    void               SetToolbarVisible(bool visible);
    [[nodiscard]] bool IsToolbarVisible() const;

    // Unified draw entry point: renders the built-in toolbar/tab container and all registered widgets.
    void Draw();

    void DrawVisibilityMenuItems();
    void DrawVisibilityCheckboxes();

private:
    class ToolbarWidget;

    std::vector<Widget*>           m_widgets;
    std::unique_ptr<ToolbarWidget> m_toolbar;
    WidgetLayoutMode               m_layoutMode = WidgetLayoutMode::Standalone;
};

}  // namespace spark::ui
