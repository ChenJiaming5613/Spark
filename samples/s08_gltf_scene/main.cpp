#include "application/gltf_viewer_application.h"
#include "editor/widgets/camera_inspector_widget.h"
#include "editor/widgets/console_widget.h"
#include "editor/widgets/light_inspector_widget.h"
#include "editor/widgets/scene_hierarchy_widget.h"

namespace {

using namespace spark;

class SceneApp final : public application::GltfViewerApplication
{
public:
    std::string GetName() override { return "Spark Sample: Sponza Forward PBR"; }
    uint32_t    GetDefaultWidth() override { return 640; }
    uint32_t    GetDefaultHeight() override { return 480; }

protected:
    bool OnInit() override
    {
        GetCamera().LookAt({1.12F, -1.08F, 2.85F}, {0.14F, -0.10F, 0.F});
        GetCamera().SetPerspective({math::radians(39.F), 0.1F, 100.F});

        m_hierarchy.SetScene(&GetScene());
        m_cameraInspector.Bind(&GetCamera(), &GetCameraController());
        m_lightInspector.SetScene(&GetScene());

        m_hierarchy.SetWindowConfig({.defaultSize = {220.F, 260.F}, .defaultPosition = {10.F, 30.F}});
        m_cameraInspector.SetWindowConfig({.defaultSize = {240.F, 210.F}, .defaultPosition = {390.F, 30.F}});
        m_lightInspector.SetWindowConfig({.defaultSize = {240.F, 220.F}, .defaultPosition = {390.F, 250.F}});
        m_console.SetWindowConfig({.defaultSize = {370.F, 170.F}, .defaultPosition = {10.F, 300.F}});

        auto& widgets = GetWidgetManager();
        widgets.Register(m_hierarchy);
        widgets.Register(m_cameraInspector);
        widgets.Register(m_lightInspector);
        widgets.Register(m_console);

        return LoadGltf("RTXPT-Assets/Models/Bistro/bistro.gltf").is_valid();
    }

    void OnShutdown() override
    {
        auto& widgets = GetWidgetManager();
        widgets.Unregister(m_console);
        widgets.Unregister(m_lightInspector);
        widgets.Unregister(m_cameraInspector);
        widgets.Unregister(m_hierarchy);

        m_hierarchy.SetScene(nullptr);
        m_lightInspector.SetScene(nullptr);
        m_cameraInspector.Bind(nullptr, nullptr);
    }

private:
    editor::SceneHierarchyWidget  m_hierarchy;
    editor::CameraInspectorWidget m_cameraInspector;
    editor::LightInspectorWidget  m_lightInspector;
    editor::ConsoleWidget         m_console;
};

int SparkMain(int argc, char** argv)
{
    SceneApp app;
    return app.Run(argc, argv) ? 0 : 1;
}

}  // namespace

SPARK_APPLICATION_MAIN(SparkMain)
