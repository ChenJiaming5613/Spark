#include <glm/gtc/quaternion.hpp>

#include "application/application.h"
#include "application/window_input.h"
#include "asset/gltf_importer.h"
#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"
#include "render/render_system.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"
#include "scene/scene_system.h"
#include "scene/scene_components.h"

namespace {

using namespace spark;

class SceneApp final : public application::Application
{
public:
    SceneApp()
    {
        m_camera.LookAt({1.12F, -1.08F, 2.85F}, {0.14F, -0.10F, 0.F});
        m_camera.SetPerspective({glm::radians(39.F), 0.1F, 100.F});
    }

    ~SceneApp() override
    {
        if(m_initializedDevice)
            m_initializedDevice->WaitIdle();
    }

    std::string GetName() override { return "Spark Sample: DamagedHelmet Forward PBR"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool RenderFrame(double deltaTime, double) override
    {
        auto& device = GetWSI().GetDevice();
        if(!m_initializedDevice && !InitResources(device))
            return false;

        auto windowInput = GetWindowInput();
        if(windowInput.keyboardFocused && windowInput.rightMousePressed && windowInput.rightMouseDown && !windowInput.relativeMouseEnabled)
        {
            const bool captured = SetRelativeMouseMode(true);
            windowInput         = GetWindowInput();
            if(!captured)
                windowInput.relativeMouseEnabled = false;
        }

        using application::Key;
        const auto axis = [&](Key positive, Key negative) {
            return float(windowInput.IsKeyDown(positive)) - float(windowInput.IsKeyDown(negative));
        };

        const camera::CameraControlInput input{
            .move       = {axis(Key::D, Key::A), axis(Key::E, Key::Q), axis(Key::W, Key::S)},
            .lookDelta  = {windowInput.mouseDeltaX, windowInput.mouseDeltaY},
            .wheelDelta = windowInput.wheelDeltaY,
            .active     = windowInput.keyboardFocused && windowInput.rightMouseDown && windowInput.relativeMouseEnabled,
            .boost      = windowInput.IsKeyDown(Key::LeftShift) || windowInput.IsKeyDown(Key::RightShift),
        };
        m_flyCameraController.Update(m_camera, input, static_cast<float>(deltaTime));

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
        return true;
    }

    rhi::Device*                m_initializedDevice = nullptr;
    scene::SceneSystem          m_sceneSystem;
    render::RenderSystem        m_renderSystem;
    camera::PerspectiveCamera   m_camera;
    camera::FlyCameraController m_flyCameraController;
};

int SparkMain(int, char**)
{
    SceneApp app;
    return app.Run() ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
