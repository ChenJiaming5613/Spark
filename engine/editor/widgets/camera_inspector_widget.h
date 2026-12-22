#pragma once

#include <string>

#include "editor/widgets/widget.h"

namespace spark::camera {
class FlyCameraController;
class PerspectiveCamera;
}  // namespace spark::camera

namespace spark::editor {

// Inspects and edits a PerspectiveCamera and optional FlyCameraController.
// Borrows camera/controller pointers; callers must outlive or rebind before destruction.
class CameraInspectorWidget final : public Widget
{
public:
    explicit CameraInspectorWidget(camera::PerspectiveCamera*   camera     = nullptr,
                                   camera::FlyCameraController* controller = nullptr,
                                   std::string                  title      = "Camera Inspector");

    void Bind(camera::PerspectiveCamera* camera, camera::FlyCameraController* controller = nullptr);
    [[nodiscard]] camera::PerspectiveCamera*   GetCamera() const { return m_camera; }
    [[nodiscard]] camera::FlyCameraController* GetController() const { return m_controller; }

    void DrawContent() override;

private:
    camera::PerspectiveCamera*   m_camera     = nullptr;
    camera::FlyCameraController* m_controller = nullptr;
};

}  // namespace spark::editor
