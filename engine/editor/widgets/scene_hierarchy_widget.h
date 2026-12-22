#pragma once

#include <flecs.h>
#include <imgui.h>
#include <string>

#include "editor/widgets/widget.h"

namespace spark::scene {
class Scene;
}

namespace spark::editor {

// Displays the scene's entity hierarchy as a Unity-like tree with filtering and single selection.
// Borrows Scene*; callers must clear or outlive the bound scene.
class SceneHierarchyWidget final : public Widget
{
public:
    explicit SceneHierarchyWidget(scene::Scene* scene = nullptr, std::string title = "Scene Hierarchy");

    void                        SetScene(scene::Scene* scene);
    [[nodiscard]] scene::Scene* GetScene() const { return m_scene; }

    [[nodiscard]] flecs::entity GetSelectedEntity() const;
    void                        SetSelectedEntity(flecs::entity entity);

    void DrawContent() override;

private:
    bool MatchesFilter(flecs::entity entity) const;
    void DrawEntityNode(flecs::entity entity);

    scene::Scene*   m_scene = nullptr;
    flecs::entity   m_selected{};
    ImGuiTextFilter m_filter;
};

}  // namespace spark::editor
