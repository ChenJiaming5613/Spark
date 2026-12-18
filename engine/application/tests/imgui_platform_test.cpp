#include "application/imgui_platform_sdl3.h"

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>

#include "application/application.h"
#include "application/application_platform_headless.h"
#include "application/application_platform_sdl3.h"
#include "render/ui/imgui_layer.h"

namespace {
using namespace spark;

class TestApplication final : public application::Application
{
    bool RenderFrame(double, double) override { return true; }
};

class UnknownWindow final : public rhi::WSIPlatform
{
public:
    bool Init(const std::string&, uint32_t, uint32_t) override { return false; }
    bool PollEvents() override { return false; }
    VkSurfaceKHR CreateSurface(VkInstance) override { return VK_NULL_HANDLE; }
    std::vector<const char*> GetInstanceExtensions() override { return {}; }
    uint32_t GetSurfaceWidth() override { return 0; }
    uint32_t GetSurfaceHeight() override { return 0; }
};

class FailingPlatform final : public render::ImGuiPlatform
{
public:
    bool Init() override
    {
        sawContext = ImGui::GetCurrentContext() != nullptr;
        return false;
    }
    void NewFrame() override {}
    void AttachInput(const event::InputFilter&) override { ++attachments; }
    void DetachInput() override {}
    void Shutdown() override { ++shutdowns; }

    bool sawContext  = false;
    int  attachments = 0;
    int  shutdowns   = 0;
};
}  // namespace

TEST_CASE("ImGui factory preserves ownership and skips headless windows", "[application][imgui]")
{
    application::ApplicationPlatformHeadless headless;
    TestApplication                          app;
    std::unique_ptr<render::ImGuiPlatform>   platform;
    app.GetWSI().SetWSIPlatform(&headless);

    CHECK_FALSE(app.PrefersTouchInput());
    CHECK(application::CreateImGuiPlatform(app, platform));
    CHECK_FALSE(platform);

    platform = std::make_unique<FailingPlatform>();
    const auto* original = platform.get();
    CHECK_FALSE(application::CreateImGuiPlatform(app, platform));
    CHECK(platform.get() == original);
}

TEST_CASE("ImGui factory rejects an uninitialized SDL window", "[application][imgui]")
{
    application::ApplicationPlatformSDL3    window;
    TestApplication                         app;
    std::unique_ptr<render::ImGuiPlatform>  platform;
    app.GetWSI().SetWSIPlatform(&window);
    CHECK_FALSE(application::CreateImGuiPlatform(app, platform));
    CHECK_FALSE(platform);
}

TEST_CASE("ImGui factory reports an unsupported platform", "[application][imgui]")
{
    UnknownWindow                          window;
    TestApplication                        app;
    std::unique_ptr<render::ImGuiPlatform> platform;
    app.GetWSI().SetWSIPlatform(&window);
    CHECK_FALSE(application::CreateImGuiPlatform(app, platform));
    CHECK_FALSE(platform);
}

TEST_CASE("ImGui platform failure releases the context before GPU initialization", "[application][imgui]")
{
    rhi::Context       context;
    rhi::Device        device;
    FailingPlatform    platform;
    render::ImGuiLayer layer;
    REQUIRE(ImGui::GetCurrentContext() == nullptr);
    CHECK_FALSE(layer.Init(context, device, platform, rhi::RenderPassInfo{}));
    CHECK(platform.sawContext);
    CHECK(ImGui::GetCurrentContext() == nullptr);
    layer.Shutdown();
    CHECK(platform.attachments == 0);
    CHECK(platform.shutdowns == 1);
}
