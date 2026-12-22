#pragma once

#include <string>

#include "editor/widgets/widget.h"

namespace spark::scene {
class Scene;
}

namespace spark::editor {

// Inspects, edits, adds, and removes DirectionalLightComponent entities in a Scene.
// Borrows Scene*; callers must outlive or clear the bound scene before destruction.
class LightInspectorWidget final : public Widget
{
public:
    explicit LightInspectorWidget(scene::Scene* scene = nullptr, std::string title = "Light Inspector");

    void                        SetScene(scene::Scene* scene) { m_scene = scene; }
    [[nodiscard]] scene::Scene* GetScene() const { return m_scene; }

    void DrawContent() override;

private:
    scene::Scene* m_scene = nullptr;
};

}  // namespace spark::editor
