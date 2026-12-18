#include <algorithm>
#include <memory>

#include "math/math.h"

#include "application/application.h"
#include "application/imgui.h"
#include "asset/gltf_importer.h"
#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"
#include "camera/fly_camera_controller_input.h"
#include "render/render_system.h"
#include "render/ui/panels/camera_panel.h"
#include "render/ui/widgets/virtual_joystick.h"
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
        m_camera.SetPerspective({math::radians(39.F), 0.1F, 100.F});
        m_flyCameraController.SetHomeView(m_camera.GetPosition(), m_camera.GetRotation());
    }

    ~SceneApp() override
    {
        // Let every submitted frame finish before RenderSystem releases the
        // UI GPU resources and detaches its borrowed platform/filter.
        if(m_initializedDevice)
            m_initializedDevice->WaitIdle();
    }

    std::string GetName() override { return "Spark Sample: Sponza Forward PBR"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    // Runs after PollEvents/WSI BeginFrame but before this frame's input is
    // filtered: initialize once, open the UI frame and register hit regions.
    bool PrepareFrame() override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_initializedDevice && !InitResources(device))
            return false;

        if(!m_renderSystem.BeginFrame())
            return false;
        if(m_renderSystem.HasImGui())
            ui::DrawCameraPanel(m_camera, m_flyCameraController);
        return true;
    }

    bool RenderFrame(double deltaTime, double) override
    {
        const float                      dt    = static_cast<float>(std::min(deltaTime, 0.1));
        const camera::CameraControlInput input = m_flyCameraControllerInput.Update(GetInputState());
        if(m_flyCameraControllerInput.WantsRelativeMouseMode() != GetInputState().IsRelativeMouseEnabled())
            SetRelativeMouseMode(m_flyCameraControllerInput.WantsRelativeMouseMode());
        m_flyCameraController.Update(m_camera, input, dt);

        auto&      device = GetWSI().GetDevice();
        auto       pass   = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        const auto extent = pass.renderArea.extent;
        if(!extent.width || !extent.height)
            return false;
        pass.clearColorValue[0]     = VkClearColorValue{.float32 = {0.04f, 0.04f, 0.04f, 1.f}};
        pass.clearDepthStencilValue = {1.f, 0};

        // The joystick is an input-state visualization, not an interactive
        // window: draw it after dispatch but never register a hit region.
        if(m_renderSystem.HasImGui() && m_flyCameraControllerInput.UsesTouch())
            ui::DrawVirtualJoystick(m_flyCameraControllerInput.GetVirtualJoystick().GetState());

        const float              aspectRatio = float(extent.width) / float(extent.height);
        const render::RenderView view{
            .viewProjection = m_camera.GetProjectionMatrix(aspectRatio) * m_camera.GetViewMatrix(),
            .cameraPosition = m_camera.GetPosition(),
        };

        auto cmd = device.AllocateCommandBuffer();
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;
        const bool recorded = m_renderSystem.Render(*cmd, pass, view);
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
        for(const auto& direction : {math::vec3(-0.7F, -0.4F, -1.F), math::vec3(0.8F, 0.5F, -0.4F)})
        {
            auto light = scene->CreateEntity();
            if(!light)
                return false;
            light.set(scene::DirectionalLightComponent{{1.F, 1.F, 1.F}, direction.x < 0 ? 4.F : 1.5F});
            light.get_mut<scene::TransformComponent>().rotation =
                math::quatLookAtRH(math::normalize(direction), math::vec3(0, 1, 0));
        }
        scene->UpdateTransforms();

        if(!application::CreateImGuiPlatform(*this, m_imguiPlatform))
            return false;

        auto pass = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        render::RenderSystemCreateInfo info{
            .device          = &device,
            .context         = &GetWSI().GetContext(),
            .imguiPlatform   = m_imguiPlatform.get(),
            .imguiRenderPass = &pass,
        };
        if(!m_renderSystem.Init(info) || !m_renderSystem.LoadScene(*scene))
            return false;
        scene->ReleaseCpuData();
        m_flyCameraControllerInput.SetUsesTouch(PrefersTouchInput());
        return true;
    }

    // Declaration order: reverse destruction releases RenderSystem (and its
    // borrowed platform/filter) before the platform adapter is destroyed.
    rhi::Device*                           m_initializedDevice = nullptr;
    scene::SceneSystem                     m_sceneSystem;
    std::unique_ptr<render::ImGuiPlatform> m_imguiPlatform;
    render::RenderSystem                   m_renderSystem;
    camera::PerspectiveCamera              m_camera;
    camera::FlyCameraController            m_flyCameraController;
    camera::FlyCameraControllerInput       m_flyCameraControllerInput;
};

int SparkMain(int argc, char** argv)
{
    SceneApp app;
    return app.Run(argc, argv) ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
