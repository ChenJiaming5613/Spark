#include "render/ui/widgets/camera_inspector_widget.h"

#include <cmath>
#include <imgui.h>
#include <utility>

#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"
#include "math/math.h"

namespace spark::ui {
namespace {

void ExtractYawPitchDegrees(const math::quat& rotation, float& yawDeg, float& pitchDeg)
{
    const math::quat orientation = math::normalize(rotation);
    const math::vec3 forward     = orientation * math::vec3{0.F, 0.F, -1.F};
    const math::vec3 right       = orientation * math::vec3{1.F, 0.F, 0.F};
    yawDeg                       = math::degrees(std::atan2(-right.z, right.x));
    pitchDeg                     = math::degrees(std::asin(math::clamp(forward.y, -1.F, 1.F)));
}

math::quat BuildYawPitchRotation(float yawDeg, float pitchDeg)
{
    const float      clampedPitch = math::clamp(pitchDeg, -89.F, 89.F);
    const math::quat yawRot       = math::angleAxis(math::radians(yawDeg), math::vec3{0.F, 1.F, 0.F});
    const math::quat pitchRot     = math::angleAxis(math::radians(clampedPitch), math::vec3{1.F, 0.F, 0.F});
    return math::normalize(yawRot * pitchRot);
}

}  // namespace

CameraInspectorWidget::CameraInspectorWidget(camera::PerspectiveCamera* camera, camera::FlyCameraController* controller, std::string title)
    : Widget(std::move(title))
    , m_camera(camera)
    , m_controller(controller)
{
    SetWindowConfig({.defaultSize = {320.F, 280.F}});
}

void CameraInspectorWidget::Bind(camera::PerspectiveCamera* camera, camera::FlyCameraController* controller)
{
    m_camera     = camera;
    m_controller = controller;
}

void CameraInspectorWidget::DrawContent()
{
    if(!m_camera)
    {
        ImGui::TextDisabled("No active camera.");
        return;
    }

    if(ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
    {
        math::vec3 position = m_camera->GetPosition();
        if(ImGui::DragFloat3("Position", &position.x, 0.05F, 0.F, 0.F, "%.3f"))
            m_camera->SetPosition(position);

        float yawDeg   = 0.F;
        float pitchDeg = 0.F;
        ExtractYawPitchDegrees(m_camera->GetRotation(), yawDeg, pitchDeg);
        bool orientationChanged = false;
        orientationChanged |= ImGui::DragFloat("Yaw (deg)", &yawDeg, 0.5F, -180.F, 180.F, "%.1f");
        orientationChanged |= ImGui::DragFloat("Pitch (deg)", &pitchDeg, 0.5F, -89.F, 89.F, "%.1f");
        if(orientationChanged)
            m_camera->SetRotation(BuildYawPitchRotation(yawDeg, pitchDeg));
    }

    if(ImGui::CollapsingHeader("Projection", ImGuiTreeNodeFlags_DefaultOpen))
    {
        camera::PerspectiveCameraDesc desc   = m_camera->GetPerspective();
        float                         fovDeg = math::degrees(desc.fovY);
        bool                          dirty  = false;

        if(ImGui::SliderFloat("FOV Y (deg)", &fovDeg, 10.F, 120.F, "%.1f"))
        {
            desc.fovY = math::radians(math::clamp(fovDeg, 1.F, 179.F));
            dirty     = true;
        }
        if(ImGui::DragFloat("Near", &desc.near, 0.01F, 0.001F, desc.far - 0.001F, "%.4f", ImGuiSliderFlags_Logarithmic))
            dirty = true;
        if(ImGui::DragFloat("Far", &desc.far, 1.0F, desc.near + 0.01F, 100000.F, "%.2f", ImGuiSliderFlags_Logarithmic))
            dirty = true;

        if(dirty && std::isfinite(desc.near) && std::isfinite(desc.far) && desc.near > 0.F && desc.far > desc.near)
            m_camera->SetPerspective(desc);
    }

    if(m_controller && ImGui::CollapsingHeader("Controller", ImGuiTreeNodeFlags_DefaultOpen))
    {
        float moveSpeed = m_controller->GetMoveSpeed();
        if(ImGui::DragFloat("Move Speed", &moveSpeed, 0.1F, 0.01F, 100.F, "%.2f", ImGuiSliderFlags_Logarithmic))
            m_controller->SetMoveSpeed(moveSpeed);

        if(ImGui::Button("Reset View"))
            m_controller->ResetView(*m_camera);
    }
}

}  // namespace spark::ui
