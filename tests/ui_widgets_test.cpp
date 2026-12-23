#include <catch2/catch_test_macros.hpp>
#include <imgui.h>

#include "base/log.h"
#include "camera/fly_camera_controller.h"
#include "camera/perspective_camera.h"
#include "input/virtual_joystick.h"
#include "editor/widgets/camera_inspector_widget.h"
#include "editor/widgets/console_widget.h"
#include "editor/widgets/light_inspector_widget.h"
#include "editor/widgets/scene_hierarchy_widget.h"
#include "editor/widgets/scene_viewport_widget.h"
#include "editor/widgets/virtual_joystick_widget.h"
#include "editor/widgets/widget.h"
#include "editor/widgets/widget_manager.h"
#include "scene/scene.h"

using namespace spark;
using namespace spark::editor;

namespace {

struct HeadlessImGuiContext
{
    HeadlessImGuiContext()
    {
        IMGUI_CHECKVERSION();
        ctx                 = ImGui::CreateContext();
        ImGuiIO& io         = ImGui::GetIO();
        io.DisplaySize      = ImVec2(1280.F, 720.F);
        io.DeltaTime        = 1.F / 60.F;
        unsigned char* data = nullptr;
        int            w    = 0;
        int            h    = 0;
        io.Fonts->GetTexDataAsRGBA32(&data, &w, &h);
    }

    ~HeadlessImGuiContext()
    {
        if(ctx)
            ImGui::DestroyContext(ctx);
    }

    void RunFrame(auto&& fn)
    {
        ImGui::NewFrame();
        fn();
        ImGui::Render();
    }

    ImGuiContext* ctx = nullptr;
};

class CountingWidget final : public Widget
{
public:
    explicit CountingWidget(std::string title, bool visible = true)
        : Widget(std::move(title), visible)
    {
    }

    void DrawContent() override { ++drawCount; }

    int drawCount = 0;
};

}  // namespace

TEST_CASE("Widget supports standalone Draw and embedded DrawContent with one implementation", "[ui][widgets]")
{
    HeadlessImGuiContext imgui;
    CountingWidget       widget("Test Panel", true);

    CHECK(widget.GetTitle() == "Test Panel");
    CHECK(widget.IsVisible());

    imgui.RunFrame([&] { widget.Draw(); });
    CHECK(widget.drawCount == 1);

    widget.SetVisible(false);
    imgui.RunFrame([&] { widget.Draw(); });
    CHECK(widget.drawCount == 1);

    // Embedded mode draws directly inside caller container regardless of standalone visibility.
    imgui.RunFrame([&] {
        if(ImGui::Begin("Host"))
            widget.DrawContent();
        ImGui::End();
    });
    CHECK(widget.drawCount == 2);
}

TEST_CASE("WidgetManager registers uniquely and draws in Standalone and Tabbed modes", "[ui][widgets]")
{
    HeadlessImGuiContext   imgui;
    WidgetManager          manager;
    CountingWidget         a("Panel A", true);
    CountingWidget         b("Panel B", false);
    input::VirtualJoystick joystick;
    joystick.Update(nullptr, {1280.F, 720.F});
    VirtualJoystickWidget overlay(&joystick);

    manager.Register(a);
    manager.Register(a);
    manager.Register(b);
    manager.Register(overlay);
    CHECK(manager.GetWidgets().size() == 3U);
    CHECK(manager.IsToolbarVisible());

    imgui.RunFrame([&] {
        manager.Draw();
        CHECK(ImGui::GetBackgroundDrawList()->VtxBuffer.Size > 0);
    });
    CHECK(a.drawCount == 1);
    CHECK(b.drawCount == 0);

    // Tabbed mode groups windowed widgets inside Tools while still drawing overlays.
    manager.SetLayoutMode(WidgetLayoutMode::Tabbed);
    CHECK(manager.GetLayoutMode() == WidgetLayoutMode::Tabbed);
    imgui.RunFrame([&] {
        manager.Draw();
        CHECK(ImGui::GetBackgroundDrawList()->VtxBuffer.Size > 0);
    });

    manager.SetToolbarVisible(false);
    CHECK_FALSE(manager.IsToolbarVisible());

    manager.Unregister(a);
    CHECK(manager.GetWidgets().size() == 2U);
    manager.Clear();
    CHECK(manager.GetWidgets().empty());
}

TEST_CASE("ConsoleWidget captures SPARK_LOG messages and enforces ring buffer capacity", "[ui][widgets]")
{
    InitializeLog();
    spdlog::set_level(spdlog::level::trace);

    {
        ConsoleWidget console("Console", 3);
        CHECK(console.GetEntryCount() == 0U);

        SPARK_LOG_INFO("message 1");
        SPARK_LOG_WARN("message 2");
        SPARK_LOG_ERROR("message 3");
        SPARK_LOG_INFO("message 4");
        CHECK(console.GetEntryCount() == 3U);

        HeadlessImGuiContext imgui;
        imgui.RunFrame([&] { console.Draw(); });

        console.Clear();
        CHECK(console.GetEntryCount() == 0U);
    }

    // Logging after ConsoleWidget destruction must remain safe (sink detached).
    SPARK_LOG_INFO("after console destroyed");
    ShutdownLog();
}

TEST_CASE("Built-in widgets render safely with null and valid bindings", "[ui][widgets]")
{
    HeadlessImGuiContext imgui;
    scene::Scene         scene;
    auto                 parent = scene.CreateEntity();
    REQUIRE(scene.SetEntityName(parent, "RootNode"));
    auto child = scene.CreateEntity(parent);
    REQUIRE(scene.SetEntityName(child, "LightNode"));
    child.set(scene::DirectionalLightComponent{.color = {1.F, 0.9F, 0.8F}, .intensity = 3.F});

    camera::PerspectiveCamera   camera;
    camera::FlyCameraController controller;

    SceneHierarchyWidget  hierarchy;
    CameraInspectorWidget cameraInspector;
    LightInspectorWidget  lightInspector;

    // Null bindings must not crash.
    imgui.RunFrame([&] {
        hierarchy.Draw();
        cameraInspector.Draw();
        lightInspector.Draw();
    });

    // Valid bindings render cleanly in both standalone and embedded modes.
    hierarchy.SetScene(&scene);
    hierarchy.SetSelectedEntity(child);
    CHECK(hierarchy.GetSelectedEntity() == child);

    cameraInspector.Bind(&camera, &controller);
    lightInspector.SetScene(&scene);

    imgui.RunFrame([&] {
        hierarchy.Draw();
        cameraInspector.Draw();
        lightInspector.Draw();
    });

    imgui.RunFrame([&] {
        if(ImGui::Begin("Combined"))
        {
            hierarchy.DrawContent();
            cameraInspector.DrawContent();
            lightInspector.DrawContent();
        }
        ImGui::End();
    });

    // Destroying the selected entity clears selection safely.
    REQUIRE(scene.DestroyEntity(child));
    CHECK_FALSE(hierarchy.GetSelectedEntity().is_valid());
}

TEST_CASE("VirtualJoystickWidget renders as a windowless overlay", "[ui][widgets]")
{
    HeadlessImGuiContext   imgui;
    input::VirtualJoystick joystick;
    joystick.Update(nullptr, {1280.F, 720.F});
    VirtualJoystickWidget widget;

    // Null binding is a safe no-op.
    imgui.RunFrame([&] { widget.Draw(); });

    widget.SetJoystick(&joystick);
    CHECK(widget.GetJoystick() == &joystick);

    imgui.RunFrame([&] {
        widget.Draw();
        CHECK(ImGui::GetBackgroundDrawList()->VtxBuffer.Size > 0);
    });

    // Sub-viewport docking mode: scales proportionally and renders clipped on the foreground draw list.
    joystick.Update(nullptr, {200.F, 100.F}, {160.F, 90.F});
    CHECK(joystick.GetState().radius < 40.F);
    CHECK(joystick.GetState().radius > 0.F);
    CHECK(joystick.GetState().center.x > 200.F);
    CHECK(joystick.GetState().center.y < 190.F);
    widget.SetClipRect(InputPassthroughRect{.min = {200.F, 100.F}, .max = {360.F, 190.F}});
    imgui.RunFrame([&] {
        widget.Draw();
        CHECK(ImGui::GetForegroundDrawList()->VtxBuffer.Size > 0);
    });
}

TEST_CASE("WidgetManager builds passthrough DockSpace layout and supports Reset Layout", "[ui][widgets][docking]")
{
    HeadlessImGuiContext imgui;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    ImGui::GetIO().IniFilename = nullptr;

    WidgetManager          manager;
    CountingWidget         hierarchy("Scene Hierarchy", true);
    CountingWidget         camera("Camera Inspector", true);
    CountingWidget         light("Light Inspector", true);
    CountingWidget         console("Console", true);
    input::VirtualJoystick joystick;
    joystick.Update(nullptr, {1280.F, 720.F});
    VirtualJoystickWidget overlay(&joystick);

    manager.SetLayoutMode(WidgetLayoutMode::Docked);
    CHECK(manager.GetLayoutMode() == WidgetLayoutMode::Docked);
    manager.Register(hierarchy);
    manager.Register(camera);
    manager.Register(light);
    manager.Register(console);
    manager.Register(overlay);

    imgui.RunFrame([&] {
        manager.Draw();
        CHECK(ImGui::GetBackgroundDrawList()->VtxBuffer.Size > 0);
    });
    CHECK(hierarchy.drawCount == 1);
    CHECK(camera.drawCount == 1);
    CHECK(light.drawCount == 1);
    CHECK(console.drawCount == 1);

    manager.RequestResetLayout();
    imgui.RunFrame([&] { manager.Draw(); });
    CHECK(hierarchy.drawCount == 2);
    CHECK(camera.drawCount == 2);
    CHECK(light.drawCount == 2);
    CHECK(console.drawCount == 2);

    manager.RequestLayoutMode(WidgetLayoutMode::Standalone);
    const auto requested = manager.ConsumeRequestedLayoutMode();
    REQUIRE(requested.has_value());
    CHECK(*requested == WidgetLayoutMode::Standalone);
    CHECK_FALSE(manager.ConsumeRequestedLayoutMode().has_value());
}

TEST_CASE("SceneViewportWidget renders aspect-fitted texture and supports standard closing", "[ui][widgets][viewport]")
{
    HeadlessImGuiContext imgui;
    SceneViewportWidget  viewport;

    CHECK(viewport.GetTitle() == "Scene");
    CHECK(viewport.IsVisible());
    CHECK(viewport.GetWindowConfig().closable);
    CHECK_FALSE(viewport.ConsumeRequestedExtent().has_value());

    viewport.SetSceneTexture(0x1234U, {1280U, 720U});
    imgui.RunFrame([&] { viewport.Draw(); });

    viewport.SetVisible(false);
    viewport.ResetFrameState();
    imgui.RunFrame([&] { viewport.Draw(); });
    CHECK_FALSE(viewport.GetImageRect().has_value());
}
