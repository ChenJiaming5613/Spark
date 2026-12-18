#include "gltf_viewer_application.h"

#include <algorithm>

#include "application/imgui.h"
#include "asset/gltf_importer.h"
#include "render/ui/panels/camera_panel.h"
#include "render/ui/widgets/virtual_joystick.h"
#include "rhi/command_buffer.h"
#include "rhi/device.h"

namespace spark::application {

GltfViewerApplication::GltfViewerApplication()
{
    m_camera.SetPosition({0.F, 0.F, 3.F});
}

GltfViewerApplication::~GltfViewerApplication() = default;

flecs::entity GltfViewerApplication::LoadGltf(const std::string& path, uint32_t sceneIndex)
{
    if(!m_initializing)
    {
        SPARK_LOG_ERROR("LoadGltf must be called during OnInit, before scene upload.");
        return {};
    }
    return asset::ImportGLTF(GetScene(), path.c_str(), {.sceneIndex = sceneIndex});
}

bool GltfViewerApplication::InitViewer()
{
    auto& device = GetWSI().GetDevice();
    if(!CreateImGuiPlatform(*this, m_imguiPlatform))
        return false;
    auto pass = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
    if(!m_renderSystem.Init(
           {.device = &device, .context = &GetWSI().GetContext(), .imguiPlatform = m_imguiPlatform.get(), .imguiRenderPass = &pass}))
        return false;

    auto* scene = m_sceneSystem.CreateScene();
    if(scene == nullptr)
        return false;
    m_cameraInput.SetUsesTouch(PrefersTouchInput());
    m_initializing   = true;
    const bool ready = OnInit();
    m_initializing   = false;
    if(!ready)
        return false;

    m_controller.SetHomeView(m_camera.GetPosition(), m_camera.GetRotation());
    // The forward shader has no ambient term. Provide a key and fill light
    // only when the sample did not supply its own lighting.
    if(scene->GetWorld().count<scene::DirectionalLightComponent>() == 0)
    {
        for(const auto& direction : {math::vec3(-0.7F, -0.4F, -1.F), math::vec3(0.8F, 0.5F, -0.4F)})
        {
            auto light = scene->CreateEntity();
            if(!light)
                return false;
            light.set(scene::DirectionalLightComponent{.color = {1.F, 1.F, 1.F}, .intensity = direction.x < 0 ? 4.F : 1.5F});
            light.get_mut<scene::TransformComponent>().rotation =
                math::quatLookAtRH(math::normalize(direction), math::vec3(0, 1, 0));
        }
    }
    scene->UpdateTransforms();
    if(!m_renderSystem.LoadScene(*scene))
        return false;
    scene->ReleaseCpuData();
    return true;
}

bool GltfViewerApplication::PrepareFrame()
{
    if((m_sceneSystem.GetActiveScene() == nullptr) && !InitViewer())
        return false;
    if(!m_renderSystem.BeginFrame())
        return false;
    if(m_renderSystem.HasImGui())
    {
        if(m_showCameraPanel)
            ui::DrawCameraPanel(m_camera, m_controller);
        OnUI();
    }
    return true;
}

bool GltfViewerApplication::RenderFrame(double deltaTime, double elapsedTime)
{
    const bool lock = m_enableController && m_cameraInput.WantsRelativeMouseMode();
    if(lock != m_cameraInput.IsRelativeMouseEnabled())
        SetRelativeMouseMode(lock);
    if(m_enableController)
        m_controller.Update(m_camera, m_cameraInput.GetControlInput(), static_cast<float>(std::min(deltaTime, 0.1)));
    OnUpdate(static_cast<float>(deltaTime), elapsedTime);
    GetScene().UpdateTransforms();

    if(m_enableController && m_renderSystem.HasImGui() && m_cameraInput.UsesTouch())
        ui::DrawVirtualJoystick(m_cameraInput.GetVirtualJoystick().GetState());

    auto&      device = GetWSI().GetDevice();
    const auto extent = device.GetBackbufferImageView().GetImage().GetExtent();
    if(extent.width == 0U || extent.height == 0U)
        return false;
    const float              aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
    const render::RenderView view{
        .viewProjection = m_camera.GetProjectionMatrix(aspect) * m_camera.GetViewMatrix(),
        .cameraPosition = m_camera.GetPosition(),
    };
    auto cmd = device.AllocateCommandBuffer();
    return cmd && OnRender(*cmd, view) && !cmd->IsRenderPassOpen() && device.Submit(cmd);
}

bool GltfViewerApplication::OnRender(rhi::CommandBuffer& cmd, const render::RenderView& view)
{
    return RenderScene(cmd, view);
}

bool GltfViewerApplication::RenderScene(rhi::CommandBuffer& cmd, const render::RenderView& view)
{
    auto pass = GetWSI().GetDevice().GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
    pass.clearColorValue[0]     = VkClearColorValue{.float32 = {0.04F, 0.04F, 0.04F, 1.F}};
    pass.clearDepthStencilValue = {.depth = 1.F, .stencil = 0};
    if(!cmd.BeginRenderPass(pass))
        return false;
    const bool recorded = m_renderSystem.Render(cmd, pass, view);
    cmd.EndRenderPass();
    return recorded;
}

void GltfViewerApplication::FinishRun()
{
    if(m_sceneSystem.GetActiveScene() != nullptr)
    {
        GetWSI().GetDevice().WaitIdle();
        OnShutdown();
    }
}

}  // namespace spark::application
