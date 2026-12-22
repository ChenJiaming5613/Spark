#include "render/ui/widgets/light_inspector_widget.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <imgui.h>
#include <string>
#include <utility>
#include <vector>

#include "math/math.h"
#include "render/render_scene.h"
#include "scene/scene.h"
#include "scene/scene_components.h"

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

LightInspectorWidget::LightInspectorWidget(scene::Scene* scene, std::string title)
    : Widget(std::move(title))
    , m_scene(scene)
{
    SetWindowConfig({.defaultSize = {340.F, 360.F}});
}

void LightInspectorWidget::DrawContent()
{
    if(!m_scene)
    {
        ImGui::TextDisabled("No active scene.");
        return;
    }

    std::vector<flecs::entity> lights;
    m_scene->GetWorld().each([&](flecs::entity entity, const scene::DirectionalLightComponent&,
                                 const scene::TransformComponent&) { lights.push_back(entity); });

    ImGui::Text("Directional Lights: %zu / %u", lights.size(), render::MaxDirectionalLights);
    ImGui::SameLine();

    const bool atLimit = lights.size() >= render::MaxDirectionalLights;
    if(atLimit)
        ImGui::BeginDisabled();
    if(ImGui::Button("+ Add"))
    {
        if(auto light = m_scene->CreateEntity())
        {
            (void)m_scene->SetEntityName(light, "Directional Light");
            light.set(scene::DirectionalLightComponent{.color = {1.F, 1.F, 1.F}, .intensity = 2.F});
            light.get_mut<scene::TransformComponent>().rotation =
                math::quatLookAtRH(math::normalize(math::vec3(-0.5F, -1.F, -0.5F)), math::vec3(0.F, 1.F, 0.F));
            lights.push_back(light);
        }
    }
    if(atLimit)
        ImGui::EndDisabled();

    ImGui::Separator();

    if(lights.empty())
    {
        ImGui::TextDisabled("No directional lights in scene.");
        return;
    }

    flecs::entity pendingDelete{};
    for(flecs::entity entity : lights)
    {
        if(!entity.is_alive())
            continue;

        ImGui::PushID(reinterpret_cast<void*>(static_cast<uintptr_t>(entity.id())));

        const auto        name  = entity.name();
        const std::string label = name.size() > 0 ? std::string(name.c_str(), name.size()) :
                                                    ("Directional Light #" + std::to_string(entity.id()));

        if(ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
        {
            auto& light     = entity.get_mut<scene::DirectionalLightComponent>();
            auto& transform = entity.get_mut<scene::TransformComponent>();

            if(ImGui::ColorEdit3("Color", &light.color.x))
            {
                light.color.x = std::max(0.F, light.color.x);
                light.color.y = std::max(0.F, light.color.y);
                light.color.z = std::max(0.F, light.color.z);
            }

            if(ImGui::DragFloat("Intensity", &light.intensity, 0.05F, 0.F, 100.F, "%.2f"))
                light.intensity = std::max(0.F, light.intensity);

            float yawDeg   = 0.F;
            float pitchDeg = 0.F;
            ExtractYawPitchDegrees(transform.rotation, yawDeg, pitchDeg);
            bool dirChanged = false;
            dirChanged |= ImGui::DragFloat("Yaw (deg)", &yawDeg, 0.5F, -180.F, 180.F, "%.1f");
            dirChanged |= ImGui::DragFloat("Pitch (deg)", &pitchDeg, 0.5F, -89.F, 89.F, "%.1f");
            if(dirChanged)
                transform.rotation = BuildYawPitchRotation(yawDeg, pitchDeg);

            const math::vec3 dir = math::normalize(transform.rotation * math::vec3{0.F, 0.F, -1.F});
            ImGui::TextDisabled("Direction: (%.2f, %.2f, %.2f)", dir.x, dir.y, dir.z);

            if(ImGui::Button("Remove"))
                pendingDelete = entity;
        }

        ImGui::PopID();
    }

    if(pendingDelete)
        (void)m_scene->DestroyEntity(pendingDelete);
}

}  // namespace spark::ui
