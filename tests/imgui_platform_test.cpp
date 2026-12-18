#include "application/imgui.h"

#include <catch2/catch_test_macros.hpp>
#include <imgui.h>

#include "application/application.h"
#include "render/ui/imgui_layer.h"

namespace {
using namespace spark;

class TestApplication final : public application::Application
{
    bool RenderFrame(double, double) override { return true; }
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
    void AttachInput(const input::InputFilter&) override { ++attachments; }
    void DetachInput() override {}
    void Shutdown() override { ++shutdowns; }

    bool sawContext  = false;
    int  attachments = 0;
    int  shutdowns   = 0;
};
}  // namespace

TEST_CASE("ImGui factory rejects an occupied output without replacing it", "[application][imgui]")
{
    TestApplication app;
    std::unique_ptr<render::ImGuiPlatform> platform = std::make_unique<FailingPlatform>();
    const auto* original = platform.get();
    CHECK_FALSE(application::CreateImGuiPlatform(app, platform));
    CHECK(platform.get() == original);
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
