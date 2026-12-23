#include "editor/widgets/widget_manager.h"

#include <algorithm>
#include <imgui.h>
#include <imgui_internal.h>
#include <string_view>

#include "editor/widgets/widget.h"

namespace spark::editor {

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
            if((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable) != 0)
            {
                const ImGuiID dockspaceId = ImGui::GetID("SparkEditorDockSpace");
                if(ImGui::DockBuilderGetNode(dockspaceId) != nullptr)
                {
                    ImGui::DockBuilderRemoveNode(dockspaceId);
                    m_manager.RequestResetLayout();
                }
                ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
            }
            ImGui::SetNextWindowPos(ImVec2(62.F, 62.F), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowSize(ImVec2(360.F, 320.F), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowCollapsed(true, ImGuiCond_FirstUseEver);
            if(ImGui::Begin(GetTitle().data()))
            {
                if((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable) != 0)
                {
                    bool docking = false;
                    if(ImGui::Checkbox("Docking Mode", &docking) && docking)
                        m_manager.RequestLayoutMode(WidgetLayoutMode::Docked);
                    ImGui::Separator();
                }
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
                if((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable) != 0)
                {
                    ImGui::Separator();
                    bool docking = (m_manager.m_layoutMode == WidgetLayoutMode::Docked);
                    if(ImGui::MenuItem("Docking Mode", nullptr, &docking))
                        m_manager.RequestLayoutMode(docking ? WidgetLayoutMode::Docked : WidgetLayoutMode::Tabbed);
                    if(m_manager.m_layoutMode == WidgetLayoutMode::Docked)
                    {
                        if(ImGui::MenuItem("Reset Layout"))
                            m_manager.RequestResetLayout();
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }

        if(m_manager.m_layoutMode == WidgetLayoutMode::Docked && (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable) != 0)
        {
            DrawDockSpace();
        }
        else if((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable) != 0)
        {
            const ImGuiID dockspaceId = ImGui::GetID("SparkEditorDockSpace");
            if(ImGui::DockBuilderGetNode(dockspaceId) != nullptr)
            {
                ImGui::DockBuilderRemoveNode(dockspaceId);
                m_manager.RequestResetLayout();
            }
        }
    }

private:
    void DrawDockSpace()
    {
        const ImGuiViewport* viewport    = ImGui::GetMainViewport();
        const ImGuiID        dockspaceId = ImGui::GetID("SparkEditorDockSpace");
        const bool needsLayout = m_manager.m_resetLayoutRequested || (ImGui::DockBuilderGetNode(dockspaceId) == nullptr);

        if(needsLayout)
        {
            BuildDefaultDockLayout(dockspaceId, viewport->WorkSize);
            m_manager.m_resetLayoutRequested = false;
        }

        ImGui::DockSpaceOverViewport(dockspaceId, viewport, ImGuiDockNodeFlags_None);
    }

    void BuildDefaultDockLayout(ImGuiID dockspaceId, ImVec2 size)
    {
        ImGui::DockBuilderRemoveNode(dockspaceId);
        ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspaceId, size);

        ImGuiID dockMain        = dockspaceId;
        ImGuiID dockLeft        = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left, 0.20F, nullptr, &dockMain);
        ImGuiID dockRight       = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.24F, nullptr, &dockMain);
        ImGuiID dockBottom      = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down, 0.25F, nullptr, &dockMain);
        ImGuiID dockRightBottom = ImGui::DockBuilderSplitNode(dockRight, ImGuiDir_Down, 0.50F, nullptr, &dockRight);

        for(Widget* widget : m_manager.m_widgets)
        {
            if(!widget || !widget->UsesWindow())
                continue;
            const std::string_view title = widget->GetTitle();
            if(title == "Scene")
                ImGui::DockBuilderDockWindow(title.data(), dockMain);
            else if(title == "Scene Hierarchy")
                ImGui::DockBuilderDockWindow(title.data(), dockLeft);
            else if(title == "Camera Inspector")
                ImGui::DockBuilderDockWindow(title.data(), dockRight);
            else if(title == "Light Inspector")
                ImGui::DockBuilderDockWindow(title.data(), dockRightBottom);
            else if(title == "Console")
                ImGui::DockBuilderDockWindow(title.data(), dockBottom);
        }

        ImGui::DockBuilderFinish(dockspaceId);
    }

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

std::optional<WidgetLayoutMode> WidgetManager::ConsumeRequestedLayoutMode()
{
    auto requested = m_requestedLayoutMode;
    m_requestedLayoutMode.reset();
    return requested;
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

    if(m_layoutMode == WidgetLayoutMode::Standalone || m_layoutMode == WidgetLayoutMode::Docked)
    {
        for(Widget* widget : m_widgets)
        {
            if(widget && widget->UsesWindow())
            {
                if(m_layoutMode == WidgetLayoutMode::Standalone)
                    ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
                widget->Draw();
            }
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

}  // namespace spark::editor
