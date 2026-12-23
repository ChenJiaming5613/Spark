#pragma once

#include <memory>

#include "application/application.h"
#include "camera/fly_camera_controller.h"
#include "camera/fly_camera_controller_input.h"
#include "camera/perspective_camera.h"
#include "editor/imgui_layer.h"
#include "editor/imgui_platform.h"
#include "editor/widgets/scene_viewport_widget.h"
#include "editor/widgets/virtual_joystick_widget.h"
#include "editor/widgets/widget_manager.h"
#include "render/render_system.h"
#include "scene/scene_system.h"

namespace spark::application {

class GltfViewerApplication : public Application
{
public:
    GltfViewerApplication();
    ~GltfViewerApplication() override;

protected:
    virtual bool OnInit() { return true; }
    virtual void OnUI() {}
    virtual void OnUpdate(float /*deltaTime*/, double /*elapsedTime*/) {}
    // The default hook delegates recording and submission to RenderSystem.
    virtual bool OnRender(const render::RenderView& view);
    // Called once if OnInit was entered, even on partial initialization.
    virtual void OnShutdown() {}

    // Only in OnInit. Each successful import returns its own root in GetScene().
    [[nodiscard]] flecs::entity LoadGltf(const std::string& path, uint32_t sceneIndex = scene::InvalidIndex);
    [[nodiscard]] bool          RenderScene(const render::RenderView& view);

    // Available from OnInit through OnShutdown.
    scene::Scene&                GetScene() { return *m_sceneSystem.GetActiveScene(); }
    render::RenderSystem&        GetRenderSystem() { return m_renderSystem; }
    camera::PerspectiveCamera&   GetCamera() { return m_camera; }
    camera::FlyCameraController& GetCameraController() { return m_controller; }
    editor::WidgetManager&       GetWidgetManager() { return m_widgetManager; }
    [[nodiscard]] bool           HasImGui() const { return m_imguiLayer.IsInitialized(); }

    void SetCameraControllerEnabled(bool enabled) { m_enableController = enabled; }

    bool PrepareFrame() final;
    bool RenderFrame(double deltaTime, double elapsedTime) final;
    void FinishRun() final;

private:
    bool               InitViewer();
    [[nodiscard]] bool UsesCompositeViewport() const
    {
        return m_imguiLayer.IsInitialized() && m_widgetManager.GetLayoutMode() == editor::WidgetLayoutMode::Docked;
    }

    // RenderSystem borrows Scene and ImGuiPass; ImGuiLayer borrows ImGuiPlatform.
    // Destroy in reverse order: m_renderSystem -> m_imguiLayer -> m_imguiPlatform -> m_sceneSystem.
    scene::SceneSystem                     m_sceneSystem;
    std::unique_ptr<editor::ImGuiPlatform> m_imguiPlatform;
    editor::ImGuiLayer                     m_imguiLayer;
    render::RenderSystem                   m_renderSystem;
    camera::PerspectiveCamera              m_camera;
    camera::FlyCameraController            m_controller;
    camera::FlyCameraControllerInput       m_cameraInput{GetEventManager()};
    editor::SceneViewportWidget            m_viewportWidget;
    editor::VirtualJoystickWidget          m_virtualJoystickWidget{&m_cameraInput.GetVirtualJoystick()};
    editor::WidgetManager                  m_widgetManager;
    VkExtent2D                             m_sceneExtent      = editor::SceneViewportWidget::kDefaultSceneExtent;
    bool                                   m_initializing     = false;
    bool                                   m_enableController = true;
};

}  // namespace spark::application
