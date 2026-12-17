#pragma once

namespace spark::camera {
class Camera;
class FlyCameraController;
}  // namespace spark::camera

namespace spark::ui {
void DrawCameraPanel(camera::Camera& camera, camera::FlyCameraController& controller);
}
