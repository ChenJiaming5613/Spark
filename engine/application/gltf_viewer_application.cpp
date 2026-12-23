#include "gltf_viewer_application.h"

#include <algorithm>

#include "application/imgui.h"
#include "asset/gltf_importer.h"
#include "profiler/profiler.h"
#include "rhi/device.h"

namespace spark::application {

GltfViewerApplication::GltfViewerApplication()
{
    m_camera.SetPosition({0.F, 0.F, 3.F});
}

GltfViewerApplication::~GltfViewerApplication() = default;

flecs::entity GltfViewerApplication::LoadGltf(const std::string& path, uint32_t sceneIndex)
{
    SPARK_PROFILE_SCOPE("GltfViewer::LoadGltf");
    if(!m_initializing)
    {
        SPARK_LOG_ERROR("LoadGltf must be called during OnInit, before scene upload.");
        return {};
    }
    return asset::ImportGLTF(GetScene(), path.c_str(), {.sceneIndex = sceneIndex});
}

bool GltfViewerApplication::InitViewer()
{
    SPARK_PROFILE_SCOPE("GltfViewer::InitViewer");
    auto& device = GetWSI().GetDevice();
    if(!CreateImGuiPlatform(*this, m_imguiPlatform))
        return false;
    if(!m_renderSystem.Init(device))
        return false;
    const auto initialLayout = PrefersTouchInput() ? editor::WidgetLayoutMode::Tabbed : editor::WidgetLayoutMode::Docked;
    m_widgetManager.SetLayoutMode(initialLayout);
    if(m_imguiPlatform)
    {
        const bool composite = (initialLayout == editor::WidgetLayoutMode::Docked);
        const auto passType = composite ? rhi::BackbufferRenderPassType::ColorOnly : rhi::BackbufferRenderPassType::ColorDepth;
        const auto initialPass = device.GetBackbufferRenderPassInfo(passType);
        if(initialPass.colorAttachmentCount == 0 || !initialPass.colorAttachments[0] || (!composite && !initialPass.depthStencilAttachment))
            return false;
        const editor::ImGuiLayerConfig uiConfig{
            .enableDocking = true,
            .passMode      = composite ? editor::ImGuiPassMode::Composite : editor::ImGuiPassMode::Overlay,
        };
        if(!m_imguiLayer.Init(GetWSI().GetContext(), device, *m_imguiPlatform, initialPass, uiConfig))
            return false;
        m_renderSystem.SetPostSceneGraphBuilder([this](render::RenderGraph& graph, std::string_view) -> std::string_view {
            graph.AddPass("ImGui", m_imguiLayer.GetPass());
            return "FinalColor";
        });
        if(composite)
        {
            m_renderSystem.SetSceneExtent(m_sceneExtent);
            m_widgetManager.Register(m_viewportWidget);
        }
    }

    auto* scene = m_sceneSystem.CreateScene();
    if(scene == nullptr)
        return false;
    m_cameraInput.SetUsesTouch(PrefersTouchInput());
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
    {
        SPARK_PROFILE_SCOPE("RenderSystem::LoadScene");
        if(!m_renderSystem.LoadScene(*scene))
            return false;
    }
    scene->ReleaseCpuData();
    return true;
}

bool GltfViewerApplication::PrepareFrame()
{
    if((m_sceneSystem.GetActiveScene() == nullptr) && !InitViewer())
        return false;
    if(m_imguiLayer.IsInitialized())
    {
        if(const auto requestedMode = m_widgetManager.ConsumeRequestedLayoutMode())
        {
            if(*requestedMode != m_widgetManager.GetLayoutMode())
            {
                m_widgetManager.SetLayoutMode(*requestedMode);
                if(*requestedMode == editor::WidgetLayoutMode::Docked)
                {
                    m_widgetManager.Register(m_viewportWidget);
                }
                else
                {
                    m_widgetManager.Unregister(m_viewportWidget);
                    m_imguiLayer.SetInputPassthroughRect(std::nullopt);
                    m_imguiLayer.SetKeyboardPassthrough(false);
                    m_virtualJoystickWidget.SetClipRect(std::nullopt);
                    m_cameraInput.SetTouchRegion(std::nullopt);
                }
            }
        }
        if(const auto requestedExtent = m_viewportWidget.ConsumeRequestedExtent())
            m_sceneExtent = *requestedExtent;

        const bool composite = UsesCompositeViewport();
        m_renderSystem.SetSceneExtent(composite ? std::optional{m_sceneExtent} : std::nullopt);

        auto& device = GetWSI().GetDevice();
        const auto passType = composite ? rhi::BackbufferRenderPassType::ColorOnly : rhi::BackbufferRenderPassType::ColorDepth;
        const auto passInfo = device.GetBackbufferRenderPassInfo(passType);
        if(passInfo.colorAttachmentCount == 0 || !passInfo.colorAttachments[0] || (!composite && !passInfo.depthStencilAttachment))
            return false;
        const auto passMode = composite ? editor::ImGuiPassMode::Composite : editor::ImGuiPassMode::Overlay;
        if(!m_imguiLayer.EnsureRenderPass(GetWSI().GetContext(), device, passInfo, passMode, [&] {
               device.WaitIdle();
               m_renderSystem.ResetGraph();
           }))
            return false;

        m_viewportWidget.ResetFrameState();
        if(composite)
            m_viewportWidget.SetSceneTexture(m_imguiLayer.GetSceneTextureId(device.GetFrameContextIndex()), m_sceneExtent);
        m_virtualJoystickWidget.SetVisible(m_enableController && m_cameraInput.UsesTouch()
                                           && (!composite || m_virtualJoystickWidget.GetClipRect().has_value()));

        {
            SPARK_PROFILE_SCOPE("ImGui::BuildUI");
            m_imguiLayer.NewFrame();
            m_widgetManager.Draw();
            OnUI();
        }

        const auto imageRect = composite ? m_viewportWidget.GetImageRect() : std::nullopt;
        m_imguiLayer.SetInputPassthroughRect(imageRect);
        m_imguiLayer.SetKeyboardPassthrough(composite && m_viewportWidget.IsFocused());
        m_virtualJoystickWidget.SetClipRect(imageRect);
        if(imageRect)
            m_cameraInput.SetTouchRegion(camera::TouchRegion{.min = imageRect->min, .max = imageRect->max});
        else
            m_cameraInput.SetTouchRegion(std::nullopt);
    }
    else
    {
        m_virtualJoystickWidget.SetVisible(false);
        m_cameraInput.SetTouchRegion(std::nullopt);
    }
    return true;
}

bool GltfViewerApplication::RenderFrame(double deltaTime, double elapsedTime)
{
    const bool lock = m_enableController && m_cameraInput.WantsRelativeMouseMode();
    if(lock != m_cameraInput.IsRelativeMouseEnabled())
        SetRelativeMouseMode(lock);
    {
        SPARK_PROFILE_SCOPE("GltfViewer::Update");
        if(m_enableController)
            m_controller.Update(m_camera, m_cameraInput.GetControlInput(), static_cast<float>(std::min(deltaTime, 0.1)));
        OnUpdate(static_cast<float>(deltaTime), elapsedTime);
        GetScene().UpdateTransforms();
    }

    auto&      device = GetWSI().GetDevice();
    const auto extent = device.GetBackbufferImageView().GetImage().GetExtent();
    if(extent.width == 0U || extent.height == 0U)
    {
        m_imguiLayer.CancelFrame();
        return false;
    }
    const auto               renderExtent = UsesCompositeViewport() ? m_sceneExtent : extent;
    const float              aspect = static_cast<float>(renderExtent.width) / static_cast<float>(renderExtent.height);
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
    SPARK_PROFILE_SCOPE("GltfViewer::RenderScene");
    if(m_imguiLayer.IsFrameOpen())
    {
        SPARK_PROFILE_SCOPE("ImGui::EndFrame");
        m_imguiLayer.EndFrame();
    }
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
