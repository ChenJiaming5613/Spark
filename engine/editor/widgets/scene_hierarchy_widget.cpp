#include "editor/widgets/scene_hierarchy_widget.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "scene/scene.h"
#include "scene/scene_components.h"

namespace spark::editor {
namespace {

std::string FormatEntityLabel(flecs::entity entity)
{
    const auto name = entity.name();
    std::string label = name.size() > 0 ? std::string(name.c_str(), name.size()) : ("Entity #" + std::to_string(entity.id()));
    if(entity.has<scene::DirectionalLightComponent>())
        label += " [Light]";
    if(entity.has<scene::StaticMeshComponent>())
        label += " [Mesh]";
    return label;
}

}  // namespace

SceneHierarchyWidget::SceneHierarchyWidget(scene::Scene* scene, std::string title)
    : Widget(std::move(title))
    , m_scene(scene)
{
    SetWindowConfig({.defaultSize = {300.F, 420.F}});
}

void SceneHierarchyWidget::SetScene(scene::Scene* scene)
{
    if(m_scene != scene)
    {
        m_scene    = scene;
        m_selected = {};
    }
}

flecs::entity SceneHierarchyWidget::GetSelectedEntity() const
{
    if(!m_scene || !m_selected || m_selected.world().c_ptr() != m_scene->GetWorld().c_ptr() || !m_selected.is_alive())
        return {};
    return m_selected;
}

void SceneHierarchyWidget::SetSelectedEntity(flecs::entity entity)
{
    if(m_scene && entity && entity.world().c_ptr() == m_scene->GetWorld().c_ptr() && entity.is_alive())
        m_selected = entity;
    else
        m_selected = {};
}

bool SceneHierarchyWidget::MatchesFilter(flecs::entity entity) const
{
    const std::string label = FormatEntityLabel(entity);
    if(m_filter.PassFilter(label.c_str()))
        return true;

    bool childMatches = false;
    entity.children([&](flecs::entity child) {
        if(!childMatches && MatchesFilter(child))
            childMatches = true;
    });
    return childMatches;
}

void SceneHierarchyWidget::DrawEntityNode(flecs::entity entity)
{
    if(m_filter.IsActive() && !MatchesFilter(entity))
        return;

    std::vector<flecs::entity> children;
    entity.children([&](flecs::entity child) { children.push_back(child); });

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth;
    if(children.empty())
        flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
    if(m_selected == entity)
        flags |= ImGuiTreeNodeFlags_Selected;

    if(m_filter.IsActive() && !children.empty())
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);

    const std::string label = FormatEntityLabel(entity);
    const bool        open =
        ImGui::TreeNodeEx(reinterpret_cast<void*>(static_cast<uintptr_t>(entity.id())), flags, "%s", label.c_str());

    if(ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
        m_selected = entity;

    if(open && !children.empty())
    {
        for(flecs::entity child : children)
            DrawEntityNode(child);
        ImGui::TreePop();
    }
}

void SceneHierarchyWidget::DrawContent()
{
    if(!m_scene)
    {
        ImGui::TextDisabled("No active scene.");
        return;
    }

    if(m_selected && (m_selected.world().c_ptr() != m_scene->GetWorld().c_ptr() || !m_selected.is_alive()))
        m_selected = {};

    m_filter.Draw("Filter", -1.0F);
    ImGui::Separator();

    if(ImGui::BeginChild("##HierarchyTree", ImVec2(0.F, 0.F), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
    {
        std::vector<flecs::entity> topLevel;
        m_scene->GetRootEntity().children([&](flecs::entity child) { topLevel.push_back(child); });

        if(topLevel.empty())
        {
            ImGui::TextDisabled("(Empty scene)");
        }
        else
        {
            for(flecs::entity child : topLevel)
                DrawEntityNode(child);
        }

        if(ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
            m_selected = {};
    }
    ImGui::EndChild();
}

}  // namespace spark::editor
