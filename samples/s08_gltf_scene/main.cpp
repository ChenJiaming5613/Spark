#include <algorithm>

#include <glm/gtc/quaternion.hpp>

#include "application/application.h"
#include "asset/gltf_importer.h"
#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"
#include "camera/fly_camera_input.h"
#include "ui/imgui_layer.h"
#include "ui/panels/camera_panel.h"
#include "ui/widgets/virtual_joystick.h"
#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "scene/scene_components.h"
#include "scene/scene_system.h"

namespace {

using namespace spark;

class SceneApp final : public application::Application
{
public:
    SceneApp()
    {
        m_camera.LookAt({1.12F, -1.08F, 2.85F}, {0.14F, -0.10F, 0.F});
        m_camera.SetPerspective({glm::radians(39.F), 0.1F, 100.F});
        m_flyCameraController.SetHomeView(m_camera.GetPosition(), m_camera.GetRotation());
    }

    ~SceneApp() override
    {
        // Let every submitted frame finish before the UI GPU resources it references
        // are destroyed. Shutdown detaches the filter and native callback first.
        if(m_initializedDevice)
            m_initializedDevice->WaitIdle();
        m_imguiLayer.Shutdown();
    }

    std::string GetName() override { return "Spark Sample: Sponza Forward PBR"; }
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

        if(m_imguiLayer.IsInitialized())
        {
            m_imguiLayer.NewFrame();
            ui::DrawCameraPanel(m_camera, m_flyCameraController);
        }
        return true;
    }

    bool RenderFrame(double deltaTime, double) override
    {
        const float                      dt    = static_cast<float>(std::min(deltaTime, 0.1));
        const camera::CameraControlInput input = m_flyCameraInput.Update(GetInputState());
        if(m_flyCameraInput.WantsRelativeMouseMode() != GetInputState().IsRelativeMouseEnabled())
            SetRelativeMouseMode(m_flyCameraInput.WantsRelativeMouseMode());
        m_flyCameraController.Update(m_camera, input, dt);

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
        if(m_imguiLayer.IsInitialized())
        {
            if(m_flyCameraInput.UsesTouch())
                ui::DrawVirtualJoystick(m_flyCameraInput.GetVirtualJoystick().GetState());
            m_imguiLayer.Render(*cmd);
        }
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
        if(!m_imguiLayer.Init(*this, pass))
            return false;
        m_flyCameraInput.SetUsesTouch(m_imguiLayer.UsesTouch());
        return true;
    }

    rhi::Device*                m_initializedDevice = nullptr;
    scene::SceneSystem          m_sceneSystem;
    render::RenderSystem        m_renderSystem;
    camera::PerspectiveCamera   m_camera;
    camera::FlyCameraController m_flyCameraController;
    camera::FlyCameraInput      m_flyCameraInput;
    ui::ImGuiLayer              m_imguiLayer;
};

int SparkMain(int, char**)
{
    SceneApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
