#include "gltf_viewer_application.h"

#include <algorithm>

#include "application/imgui.h"
#include "asset/gltf_importer.h"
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
    if(!m_renderSystem.Init(device))
        return false;
    if(m_imguiPlatform)
    {
        const auto initialPass = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        if(!initialPass.depthStencilAttachment || initialPass.colorAttachmentCount == 0 || !initialPass.colorAttachments[0])
            return false;
        const editor::ImGuiLayerConfig uiConfig{.enableDocking = !PrefersTouchInput()};
        if(!m_imguiLayer.Init(GetWSI().GetContext(), device, *m_imguiPlatform, initialPass, uiConfig))
            return false;
        m_renderSystem.SetPostSceneGraphBuilder([this](render::RenderGraph& graph, std::string_view) -> std::string_view {
            graph.AddPass("ImGui", m_imguiLayer.GetPass());
            return "FinalColor";
        });
    }

    auto* scene = m_sceneSystem.CreateScene();
    if(scene == nullptr)
        return false;
    m_cameraInput.SetUsesTouch(PrefersTouchInput());
    m_widgetManager.SetLayoutMode(PrefersTouchInput() ? editor::WidgetLayoutMode::Tabbed : editor::WidgetLayoutMode::Docked);
    m_widgetManager.Register(m_virtualJoystickWidget);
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
            const bool isKey = direction.x < 0.F;
            (void)scene->SetEntityName(light, isKey ? "Key Light" : "Fill Light");
            light.set(scene::DirectionalLightComponent{.color = {1.F, 1.F, 1.F}, .intensity = isKey ? 4.F : 1.5F});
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
    m_virtualJoystickWidget.SetVisible(m_enableController && m_cameraInput.UsesTouch());
    if(m_imguiLayer.IsInitialized())
    {
        auto&      device   = GetWSI().GetDevice();
        const auto passInfo = device.GetBackbufferRenderPassInfo(rhi::BackbufferRenderPassType::ColorDepth);
        if(!passInfo.depthStencilAttachment)
            return false;
        if(!m_imguiLayer.EnsureRenderPass(GetWSI().GetContext(), device, passInfo, [&] {
               device.WaitIdle();
               m_renderSystem.ResetGraph();
           }))
            return false;
        m_imguiLayer.NewFrame();
        m_widgetManager.Draw();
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

    auto&      device = GetWSI().GetDevice();
    const auto extent = device.GetBackbufferImageView().GetImage().GetExtent();
    if(extent.width == 0U || extent.height == 0U)
    {
        m_imguiLayer.CancelFrame();
        return false;
    }
    const float              aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
    const render::RenderView view{
        .viewProjection = m_camera.GetProjectionMatrix(aspect) * m_camera.GetViewMatrix(),
        .cameraPosition = m_camera.GetPosition(),
    };
    const bool rendered = OnRender(view);
    if(m_imguiLayer.IsFrameOpen())
        m_imguiLayer.CancelFrame();
    return rendered;
}

bool GltfViewerApplication::OnRender(const render::RenderView& view)
{
    return RenderScene(view);
}

bool GltfViewerApplication::RenderScene(const render::RenderView& view)
{
    if(m_imguiLayer.IsFrameOpen())
        m_imguiLayer.EndFrame();
    return m_renderSystem.Render(view);
}

void GltfViewerApplication::FinishRun()
{
    if(m_sceneSystem.GetActiveScene() != nullptr)
    {
        GetWSI().GetDevice().WaitIdle();
        OnShutdown();
    }
    m_widgetManager.Clear();
    m_renderSystem.SetPostSceneGraphBuilder(nullptr);
    m_imguiLayer.Shutdown();
}

}  // namespace spark::application
