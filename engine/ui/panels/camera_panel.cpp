#include "camera_panel.h"
#include <cmath>
#include <imgui.h>
#include <glm/gtc/quaternion.hpp>
#include "camera/camera.h"
#include "camera/fly_camera_controller.h"
#include "ui/imgui_layer.h"

namespace spark::ui {
constexpr const char* kFlyHelp = "RMB + WASD/QE; touch: left half joystick, right half look";

void DrawCameraPanel(camera::Camera& camera, camera::FlyCameraController& controller)
{
    ImGui::SetNextWindowPos(ImVec2(16.F, 16.F), ImGuiCond_FirstUseEver);
    const bool visible = ImGui::Begin("Spark", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGuiLayer::RegisterCurrentWindow();
    if(visible && ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
    {
        float speed = controller.GetMoveSpeed();
        if(ImGui::SliderFloat("Move Speed", &speed, 0.1F, 50.F, "%.2f", ImGuiSliderFlags_Logarithmic))
            controller.SetMoveSpeed(speed);
        ImGui::SameLine();
        if(ImGui::Button("Reset"))
            controller.ResetView(camera);

        const glm::quat orientation = glm::normalize(camera.GetRotation());
        const glm::vec3 forward     = orientation * glm::vec3{0.F, 0.F, -1.F};
        const glm::vec3 right       = orientation * glm::vec3{1.F, 0.F, 0.F};
        const float     yaw         = glm::degrees(std::atan2(-right.z, right.x));
        const float     pitch       = glm::degrees(std::asin(glm::clamp(forward.y, -1.F, 1.F)));
        const glm::vec3 position    = camera.GetPosition();
        ImGui::Text("Position: %.2f %.2f %.2f", position.x, position.y, position.z);
        ImGui::Text("Yaw %.1f  Pitch %.1f", yaw, pitch);
        ImGui::TextDisabled("%s", kFlyHelp);
    }
    ImGui::End();
}

}  // namespace spark::ui
