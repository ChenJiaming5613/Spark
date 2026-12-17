#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

#include <imgui.h>

#include "application/application.h"
#include "asset/gltf_importer.h"
#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"
#include "common/fly_camera_input.h"
#include "common/ui_integration.h"
#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "scene/scene_components.h"
#include "scene/scene_system.h"

namespace {

using namespace spark;

constexpr const char* kFlyHelp = "RMB + WASD/QE; touch: left half joystick, right half look";

class SceneApp final : public application::Application
{
public:
    SceneApp()
    {
        m_camera.LookAt({1.12F, -1.08F, 2.85F}, {0.14F, -0.10F, 0.F});
        m_camera.SetPerspective({glm::radians(39.F), 0.1F, 100.F});
        m_flyCameraController.SetHomeView(m_camera.GetPosition(), m_camera.GetRotation());
        m_flyInput = sample::FlyCameraInput([this](bool enabled) { return SetRelativeMouseMode(enabled); });
    }

    ~SceneApp() override
    {
        // Let every submitted frame finish before the UI GPU resources it references
        // are destroyed. Shutdown detaches the filter and native callback first.
        if(m_initializedDevice)
            m_initializedDevice->WaitIdle();
        m_ui.Shutdown();
    }

    std::string GetName() override { return "Spark Sample: DamagedHelmet Forward PBR"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    // Runs after PollEvents/WSI BeginFrame but before this frame's input is
    // filtered: initialize once, build the ImGui frame and register hit regions.
    bool PrepareFrame() override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_initializedDevice && !InitResources(device))
            return false;

        if(m_ui.IsInitialized())
        {
            m_ui.GetLayer().NewFrame();
            DrawPanel();
        }
        return true;
    }

    bool RenderFrame(double deltaTime, double) override
    {
        const float                      dt    = static_cast<float>(std::min(deltaTime, 0.1));
        const camera::CameraControlInput input = m_flyInput.Update(GetInputState(), dt);
        m_flyCameraController.Update(m_camera, input, dt);

        if(m_ui.IsInitialized())
        {
            DrawJoystickHint();
        }

        auto&      device = GetWSI().GetDevice();
        auto       pass   = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        const auto extent = pass.renderArea.extent;
        if(!extent.width || !extent.height)
            return false;
        pass.clearColorValue[0]     = VkClearColorValue{.float32 = {0.04f, 0.04f, 0.04f, 1.f}};
        pass.clearDepthStencilValue = {1.f, 0};

        const float              aspectRatio = float(extent.width) / float(extent.height);
        const render::RenderView view{
            .viewProjection = m_camera.GetProjectionMatrix(aspectRatio) * m_camera.GetViewMatrix(),
            .cameraPosition = m_camera.GetPosition(),
        };

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;
        const bool recorded = m_renderSystem.Render(*cmd, pass, view);
        if(m_ui.IsInitialized())
            m_ui.GetLayer().Render(cmd->GetCommandBuffer());
        cmd->EndRenderPass();
        return recorded && device.Submit(cmd);
    }

private:
    bool InitResources(rhi::Device& device)
    {
        m_initializedDevice  = &device;
        constexpr auto path  = "glTF-Sample-Assets/Models/Sponza/glTF/Sponza.gltf";
        auto*          scene = m_sceneSystem.CreateScene();
        if(!scene || !asset::ImportGLTF(*scene, path))
            return false;
        for(const auto& direction : {glm::vec3(-0.7F, -0.4F, -1.F), glm::vec3(0.8F, 0.5F, -0.4F)})
        {
            auto light = scene->CreateEntity();
            if(!light)
                return false;
            light.set(scene::DirectionalLightComponent{{1.F, 1.F, 1.F}, direction.x < 0 ? 4.F : 1.5F});
            light.get_mut<scene::TransformComponent>().rotation =
                glm::quatLookAtRH(glm::normalize(direction), glm::vec3(0, 1, 0));
        }
        scene->UpdateTransforms();
        if(!m_renderSystem.Init(device) || !m_renderSystem.LoadScene(*scene))
            return false;
        scene->ReleaseCpuData();

        auto pass = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        if(!m_ui.Init(*this, pass))
            return false;
#if defined(__ANDROID__)
        m_flyInput.SetUsesTouch(true);
#endif
        return true;
    }

    void DrawPanel()
    {
        ImGui::SetNextWindowPos(ImVec2(16.F, 16.F), ImGuiCond_FirstUseEver);
        ImGui::Begin("MEngine", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
        const ImVec2 windowPos  = ImGui::GetWindowPos();
        const ImVec2 windowSize = ImGui::GetWindowSize();
        m_ui.GetLayer().SetHitRegions(
            {ui::UiRect{windowPos.x, windowPos.y, windowPos.x + windowSize.x, windowPos.y + windowSize.y}});

        if(ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
        {
            float speed = m_flyCameraController.GetMoveSpeed();
            if(ImGui::SliderFloat("Move Speed", &speed, 0.1F, 50.F, "%.2f", ImGuiSliderFlags_Logarithmic))
                m_flyCameraController.SetMoveSpeed(speed);
            ImGui::SameLine();
            if(ImGui::Button("Reset"))
                m_flyCameraController.ResetView(m_camera);

            const glm::quat orientation = glm::normalize(m_camera.GetRotation());
            const glm::vec3 forward     = orientation * glm::vec3{0.F, 0.F, -1.F};
            const glm::vec3 right       = orientation * glm::vec3{1.F, 0.F, 0.F};
            const float     yaw         = glm::degrees(std::atan2(-right.z, right.x));
            const float     pitch       = glm::degrees(std::asin(glm::clamp(forward.y, -1.F, 1.F)));
            const glm::vec3 position    = m_camera.GetPosition();
            ImGui::Text("Position: %.2f %.2f %.2f", position.x, position.y, position.z);
            ImGui::Text("Yaw %.1f  Pitch %.1f", yaw, pitch);
            ImGui::TextDisabled("%s", kFlyHelp);
        }
        ImGui::End();
    }

    void DrawJoystickHint()
    {
        if(!m_flyInput.UsesTouch())
            return;
        const auto&  stick = m_flyInput.GetJoystickState();
        ImDrawList*  draw  = ImGui::GetBackgroundDrawList();
        const ImVec2 center(stick.center.x, stick.center.y);
        const float  thickness = std::max(2.F, stick.radius * 0.04F);
        if(!stick.active)
        {
            draw->AddCircle(center, stick.radius, IM_COL32(255, 255, 255, 60), 48, thickness);
            draw->AddCircleFilled(center, stick.radius * 0.35F, IM_COL32(255, 255, 255, 40), 32);
        }
        else
        {
            draw->AddCircleFilled(center, stick.radius, IM_COL32(0, 0, 0, 50), 48);
            draw->AddCircle(center, stick.radius, IM_COL32(255, 255, 255, 150), 48, thickness);
            draw->AddCircleFilled(ImVec2(stick.knob.x, stick.knob.y), stick.radius * 0.35F, IM_COL32(255, 255, 255, 140), 32);
        }
    }

    rhi::Device*                m_initializedDevice = nullptr;
    scene::SceneSystem          m_sceneSystem;
    render::RenderSystem        m_renderSystem;
    camera::PerspectiveCamera   m_camera;
    camera::FlyCameraController m_flyCameraController;
    sample::FlyCameraInput      m_flyInput;
    sample::UiIntegration       m_ui;
};

int SparkMain(int, char**)
{
    sample::ConfigureTouchHints();
    SceneApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
