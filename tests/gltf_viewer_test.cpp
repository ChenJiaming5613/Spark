#include "application/gltf_viewer_application.h"
#include "render/ui/imgui_layer.h"
#include "rhi/command_buffer.h"

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <imgui.h>
#include <vector>

namespace {
using namespace spark;

struct Viewer final : application::GltfViewerApplication
{
    std::string              calls;
    bool                     failInit    = false;
    bool                     failRender  = false;
    bool                     customLight = false;
    flecs::entity            first, second;
    event::EventSubscription inputTick =
        GetEventManager().Subscribe<input::InputStateEvent>([this](const auto&) { calls += 'I'; });

    bool OnInit() override
    {
        calls += 'A';
        SetCameraControllerEnabled(false);
        SetCameraPanelEnabled(false);
        first = LoadGltf("models/pair.gltf", 0);
        if(!first)
            return false;
        if(failInit)
            return bool(LoadGltf("models/missing.gltf"));
        second = LoadGltf("models/inline.gltf");
        if(!second)
            return false;
        if(customLight)
            GetScene().CreateEntity().set(scene::DirectionalLightComponent{});
        CHECK(first != second);
        CHECK(GetScene().GetWorld().count<scene::StaticMeshComponent>() == 6);
        return true;
    }

    void OnUI() override
    {
        calls += 'U';
        ImGui::Begin("Custom panel");
        render::ImGuiLayer::RegisterCurrentWindow();
        ImGui::TextUnformatted("Viewer test");
        ImGui::End();
    }

    void OnUpdate(float, double) override
    {
        calls += 'T';
        CHECK(GetRenderSystem().GetLoadedScene() == &GetScene());
        CHECK(GetScene().GetWorld().count<scene::DirectionalLightComponent>() == (customLight ? 1 : 2));
        first.get_mut<scene::TransformComponent>().translation.x += 1.F;
        CHECK_FALSE(LoadGltf("models/inline.gltf"));
    }

    bool OnRender(rhi::CommandBuffer& cmd, const render::RenderView& view) override
    {
        calls += 'R';
        CHECK_FALSE(cmd.IsRenderPassOpen());
        CHECK(first.get<scene::WorldTransformComponent>().matrix[3].x
              == first.get<scene::TransformComponent>().translation.x);
        return !failRender && RenderScene(cmd, view);
    }

    void OnShutdown() override { calls += 'S'; }
};
}  // namespace

TEST_CASE("Viewer imports multiple roots, dispatches before update and always cleans up", "[application][viewer][vulkan]")
{
    Viewer app;
    bool   ui = false;
    SECTION("without UI") {}
    SECTION("custom panel and lighting")
    {
        ui = app.customLight = true;
    }
    SECTION("failed second import")
    {
        app.failInit = true;
    }
    SECTION("failed render with open UI frame")
    {
        ui             = true;
        app.failRender = true;
    }

    const std::filesystem::path png = "viewer-test.png";
    REQUIRE_FALSE(std::filesystem::exists(png));
    std::vector<std::string> args{"viewer",          "--width", "96",       "--height",  "64",
                                  "--capture-frame", "2",       "--output", png.string()};
    if(ui)
        args.emplace_back("--ui");
    std::vector<char*> argv;
    for(auto& arg : args)
        argv.push_back(arg.data());
    const bool success = app.Run(static_cast<int>(argv.size()), argv.data());
    CHECK(success == (!app.failInit && !app.failRender));
    const std::string frame    = ui ? "UITR" : "ITR";
    const std::string expected = app.failInit ? "AS" : "A" + frame + (app.failRender ? "" : frame) + "S";
    CHECK(app.calls == expected);
    CHECK(std::filesystem::exists(png) == success);
    std::filesystem::remove(png);
}

TEST_CASE("Viewer help does not initialize or shut down sample resources", "[application][viewer]")
{
    Viewer app;
    char   name[] = "viewer";
    char   help[] = "--help";
    char*  args[] = {name, help, nullptr};
    CHECK(app.Run(2, args));
    CHECK(app.calls.empty());
}
