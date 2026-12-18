#include "camera_panel.h"
#include <cmath>
#include <imgui.h>
#include "math/math.h"
#include "camera/camera.h"
#include "camera/fly_camera_controller.h"
#include "render/ui/imgui_layer.h"

namespace spark::ui {
constexpr const char* kFlyHelp = "RMB + WASD/QE; touch: left half joystick, right half look";

void DrawCameraPanel(camera::Camera& camera, camera::FlyCameraController& controller)
{
    ImGui::SetNextWindowPos(ImVec2(16.F, 16.F), ImGuiCond_FirstUseEver);
    // Give ImGui a first-frame size so it need not hide the panel for measurement.
    // Subsequent frames keep the normal auto-fit behavior.
    const auto& style = ImGui::GetStyle();
    const float width = ImGui::CalcTextSize(kFlyHelp).x + 2.F * style.WindowPadding.x;
    const float height = 3.F * (ImGui::GetFrameHeight() + ImGui::GetTextLineHeight())
                         + 2.F * style.WindowPadding.y + 4.F * style.ItemSpacing.y;
    ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_FirstUseEver);
    const bool visible = ImGui::Begin("Spark", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    render::ImGuiLayer::RegisterCurrentWindow();
    if(visible && ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
    {
        float speed = controller.GetMoveSpeed();
        if(ImGui::SliderFloat("Move Speed", &speed, 0.1F, 50.F, "%.2f", ImGuiSliderFlags_Logarithmic))
            controller.SetMoveSpeed(speed);
        ImGui::SameLine();
        if(ImGui::Button("Reset"))
            controller.ResetView(camera);

        const math::quat orientation = math::normalize(camera.GetRotation());
        const math::vec3 forward     = orientation * math::vec3{0.F, 0.F, -1.F};
        const math::vec3 right       = orientation * math::vec3{1.F, 0.F, 0.F};
        const float      yaw         = math::degrees(std::atan2(-right.z, right.x));
        const float      pitch       = math::degrees(std::asin(math::clamp(forward.y, -1.F, 1.F)));
        const math::vec3 position    = camera.GetPosition();
        ImGui::Text("Position: %.2f %.2f %.2f", position.x, position.y, position.z);
        ImGui::Text("Yaw %.1f  Pitch %.1f", yaw, pitch);
        ImGui::TextDisabled("%s", kFlyHelp);
    }
    ImGui::End();
}

}  // namespace spark::ui
