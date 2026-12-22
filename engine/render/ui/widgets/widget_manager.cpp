#include "render/ui/widgets/widget_manager.h"

#include <algorithm>
#include <imgui.h>

#include "render/ui/widgets/widget.h"

namespace spark::ui {

class WidgetManager::ToolbarWidget final : public Widget
{
public:
    explicit ToolbarWidget(WidgetManager& manager)
        : Widget("Tools", true)
        , m_manager(manager)
    {
    }

    [[nodiscard]] bool UsesWindow() const override { return false; }

    void DrawContent() override
    {
        bool hasWindowedWidget = false;
        for(Widget* widget : m_manager.m_widgets)
        {
            if(widget && widget->UsesWindow())
            {
                hasWindowedWidget = true;
                break;
            }
        }
        if(!hasWindowedWidget)
            return;

        if(m_manager.m_layoutMode == WidgetLayoutMode::Tabbed)
        {
            ImGui::SetNextWindowPos(ImVec2(62.F, 62.F), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(360.F, 320.F), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowCollapsed(true, ImGuiCond_FirstUseEver);
            if(ImGui::Begin(GetTitle().data()))
            {
                if(ImGui::BeginTabBar("##WidgetManagerTabs"))
                {
                    for(Widget* widget : m_manager.m_widgets)
                    {
                        if(!widget || !widget->UsesWindow())
                            continue;
                        ImGui::PushID(widget);
                        if(ImGui::BeginTabItem(widget->GetTitle().data()))
                        {
                            widget->DrawContent();
                            ImGui::EndTabItem();
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndTabBar();
                }
            }
            ImGui::End();
            return;
        }

        if(ImGui::BeginMainMenuBar())
        {
            if(ImGui::BeginMenu("Widgets"))
            {
                m_manager.DrawVisibilityMenuItems();
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }
    }

private:
    WidgetManager& m_manager;
};

WidgetManager::WidgetManager()
    : m_toolbar(std::make_unique<ToolbarWidget>(*this))
{
}

WidgetManager::~WidgetManager() = default;

void WidgetManager::Register(Widget& widget)
{
    if(std::find(m_widgets.begin(), m_widgets.end(), &widget) == m_widgets.end())
        m_widgets.push_back(&widget);
}

void WidgetManager::Unregister(Widget& widget)
{
    m_widgets.erase(std::remove(m_widgets.begin(), m_widgets.end(), &widget), m_widgets.end());
}

void WidgetManager::Clear()
{
    m_widgets.clear();
}

void WidgetManager::SetToolbarVisible(bool visible)
{
    if(m_toolbar)
        m_toolbar->SetVisible(visible);
}

bool WidgetManager::IsToolbarVisible() const
{
    return m_toolbar && m_toolbar->IsVisible();
}

void WidgetManager::Draw()
{
    if(m_toolbar)
        m_toolbar->Draw();

    if(m_layoutMode == WidgetLayoutMode::Standalone)
    {
        for(Widget* widget : m_widgets)
        {
            if(widget && widget->UsesWindow())
                widget->Draw();
        }
    }

    // Overlay widgets (UsesWindow() == false) always draw regardless of layout mode.
    for(Widget* widget : m_widgets)
    {
        if(widget && !widget->UsesWindow())
            widget->Draw();
    }
}

void WidgetManager::DrawVisibilityMenuItems()
{
    for(Widget* widget : m_widgets)
    {
        if(!widget || !widget->UsesWindow())
            continue;
        ImGui::PushID(widget);
        bool visible = widget->IsVisible();
        if(ImGui::MenuItem(widget->GetTitle().data(), nullptr, &visible))
            widget->SetVisible(visible);
        ImGui::PopID();
    }
}

void WidgetManager::DrawVisibilityCheckboxes()
{
    for(Widget* widget : m_widgets)
    {
        if(!widget || !widget->UsesWindow())
            continue;
        ImGui::PushID(widget);
        bool visible = widget->IsVisible();
        if(ImGui::Checkbox(widget->GetTitle().data(), &visible))
            widget->SetVisible(visible);
        ImGui::PopID();
    }
}

}  // namespace spark::ui
