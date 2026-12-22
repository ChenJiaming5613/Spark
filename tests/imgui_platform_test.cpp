#include "application/imgui.h"

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>

#include "application/application.h"
#include "editor/imgui_layer.h"
#include "rhi/context.h"
#include "rhi/device.h"
#include "rhi/image.h"
#include "rhi/render_pass.h"

namespace {
using namespace spark;

class TestApplication final : public application::Application
{
    bool RenderFrame(double, double) override { return true; }
};

class FailingPlatform final : public editor::ImGuiPlatform
{
public:
    bool Init() override
    {
        sawContext = ImGui::GetCurrentContext() != nullptr;
        return false;
    }
    void NewFrame() override {}
    void AttachInput(const input::InputFilter&) override { ++attachments; }
    void DetachInput() override {}
    void Shutdown() override { ++shutdowns; }

    bool sawContext  = false;
    int  attachments = 0;
    int  shutdowns   = 0;
};

class DummyPlatform final : public editor::ImGuiPlatform
{
public:
    bool Init() override
    {
        ImGui::GetIO().IniFilename          = nullptr;
        ImGui::GetStyle().TouchExtraPadding = ImVec2(4.F, 4.F);
        return true;
    }
    void NewFrame() override
    {
        ImGuiIO& io    = ImGui::GetIO();
        io.DisplaySize = ImVec2(320.F, 240.F);
        io.DeltaTime   = 1.F / 60.F;
    }
    void AttachInput(const input::InputFilter&) override {}
    void DetachInput() override {}
    void Shutdown() override {}
};
}  // namespace

TEST_CASE("ImGui factory rejects an occupied output without replacing it", "[application][imgui]")
{
    TestApplication                        app;
    std::unique_ptr<editor::ImGuiPlatform> platform = std::make_unique<FailingPlatform>();
    const auto*                            original = platform.get();
    CHECK_FALSE(application::CreateImGuiPlatform(app, platform));
    CHECK(platform.get() == original);
}

TEST_CASE("ImGui platform failure releases the context before GPU initialization", "[application][imgui]")
{
    rhi::Context       context;
    rhi::Device        device;
    FailingPlatform    platform;
    editor::ImGuiLayer layer;
    REQUIRE(ImGui::GetCurrentContext() == nullptr);
    CHECK_FALSE(layer.Init(context, device, platform, rhi::RenderPassInfo{}));
    CHECK(platform.sawContext);
    CHECK(ImGui::GetCurrentContext() == nullptr);
    layer.Shutdown();
    CHECK(platform.attachments == 0);
    CHECK(platform.shutdowns == 1);
}

TEST_CASE("ImGuiLayer automatically captures touches on active interactive windows", "[application][imgui][vulkan]")
{
    rhi::Context context;
    REQUIRE(context.InitInstance(nullptr, 0));
    REQUIRE(context.InitDevice(nullptr, 0, VK_NULL_HANDLE));

    rhi::Device device;
    device.SetContext(context);

    auto color = device.CreateImage(rhi::ImageCreateInfo{
        .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = {64, 64},
        .usage  = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
    });
    REQUIRE(color);
    rhi::RenderPassInfo pass{};
    pass.colorAttachments[0]  = &color->GetView();
    pass.colorAttachmentCount = 1;

    DummyPlatform      platform;
    editor::ImGuiLayer layer;
    REQUIRE(layer.Init(context, device, platform, pass));

    // Expanded panel + NoMouseInputs overlay.
    layer.NewFrame();
    ImGui::SetNextWindowPos(ImVec2(20.F, 20.F));
    ImGui::SetNextWindowSize(ImVec2(100.F, 80.F));
    if(ImGui::Begin("My Panel", nullptr, ImGuiWindowFlags_NoResize))
        ImGui::TextUnformatted("Hello");
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(160.F, 20.F));
    ImGui::SetNextWindowSize(ImVec2(100.F, 80.F));
    if(ImGui::Begin("HUD Overlay", nullptr, ImGuiWindowFlags_NoInputs))
        ImGui::TextUnformatted("Overlay");
    ImGui::End();

    CHECK(layer.CaptureTouch(1, {50.F, 50.F}));
    CHECK(layer.CaptureMouseAt({50.F, 50.F}));
    CHECK(layer.CaptureTouch(1, {18.F, 50.F}));  // within TouchExtraPadding (4px)
    CHECK_FALSE(layer.CaptureTouch(1, {10.F, 50.F}));
    CHECK_FALSE(layer.CaptureTouch(1, {200.F, 50.F}));  // NoInputs overlay does not capture
    layer.CancelFrame();

    // Collapsed panel: title bar still captures, body below does not.
    layer.NewFrame();
    ImGui::SetNextWindowPos(ImVec2(20.F, 20.F));
    ImGui::SetNextWindowSize(ImVec2(100.F, 80.F));
    ImGui::SetNextWindowCollapsed(true);
    ImGui::Begin("My Panel", nullptr, ImGuiWindowFlags_NoResize);
    ImGui::End();

    CHECK(layer.CaptureTouch(1, {50.F, 28.F}));
    CHECK_FALSE(layer.CaptureTouch(1, {50.F, 85.F}));
    layer.CancelFrame();

    layer.Shutdown();

    // Docking with PassthruCentralNode: central viewport remains interactive while panels capture input.
    REQUIRE(layer.Init(context, device, platform, pass, {.enableDocking = true}));
    CHECK(layer.IsDockingEnabled());
    layer.NewFrame();
    ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
    ImGui::SetNextWindowPos(ImVec2(0.F, 0.F));
    ImGui::SetNextWindowSize(ImVec2(80.F, 240.F));
    if(ImGui::Begin("Docked Panel", nullptr, ImGuiWindowFlags_NoResize))
        ImGui::TextUnformatted("Sidebar");
    ImGui::End();
    CHECK(layer.CaptureMouseAt({40.F, 120.F}));
    CHECK_FALSE(layer.CaptureTouch(1, {200.F, 120.F}));
    CHECK_FALSE(layer.CaptureMouseAt({200.F, 120.F}));
    layer.CancelFrame();
    layer.Shutdown();
    device.WaitIdle();
}
