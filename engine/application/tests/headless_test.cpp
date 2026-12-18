#include <catch2/catch_test_macros.hpp>
#include <fstream>
#include <vector>

#include "application/application.h"
#include "application/headless_options.h"
#include "application/imgui.h"
#include "rhi/command_buffer.h"

namespace {
using namespace spark::application;

bool Parse(std::vector<std::string> args, HeadlessOptions& result)
{
    std::string        error;
    std::vector<char*> argv;
    for(auto& arg : args)
        argv.push_back(arg.data());
    const bool ok = ParseHeadlessOptions(static_cast<int>(argv.size()), argv.data(), result, error);
    CHECK(ok == error.empty());
    return ok;
}
}  // namespace

TEST_CASE("Headless arguments are explicit and transactional", "[application][headless]")
{
    HeadlessOptions result;
    REQUIRE(Parse({"sample", "--capture-frame", "1", "--output", "my dir/one.png", "--width", "320"}, result));
    CHECK(result.width == 320);
    CHECK(result.height == 0);
    CHECK_FALSE(result.enableUi);
    CHECK(result.output == "my dir/one.png");
    CHECK_FALSE(Parse({"sample"}, result));
    CHECK_FALSE(Parse({"sample", "--output", "file.png"}, result));
    CHECK_FALSE(Parse({"sample", "--capture-frame", "1"}, result));
    for(auto value : {"0", "-1", "3x", "18446744073709551616", "", "--ui"})
        CHECK_FALSE(Parse({"sample", "--output", "x.png", "--capture-frame", value}, result));
    for(auto tail : std::vector<std::vector<std::string>>{{"--width"},
                                                          {"--height", "4294967296"},
                                                          {"--width", "0"},
                                                          {"--ui", "--ui"},
                                                          {"--capture-frame", "3"},
                                                          {"--width", "1", "--width", "1"},
                                                          {"--output", "a.png"},
                                                          {"--unknown"}})
    {
        std::vector<std::string> args{"sample", "--output", "x.png", "--capture-frame", "3"};
        args.insert(args.end(), tail.begin(), tail.end());
        CHECK_FALSE(Parse(args, result));
    }
    CHECK(result.output == "my dir/one.png");
    REQUIRE(Parse({"sample", "--ui", "--output", "a.png", "--capture-frame", "5", "--height", "93"}, result));
    CHECK(result.enableUi);
    CHECK(result.captureFrame == 5);
    CHECK(result.width == 0);
    CHECK(result.height == 93);
}

TEST_CASE("Offscreen platform requires no presentation extensions", "[application][headless]")
{
    ApplicationPlatform platform;
    CHECK_FALSE(platform.Init("test", 0, 1));
    REQUIRE(platform.Init("test", 123, 91));
    CHECK(platform.GetSurfaceWidth() == 123);
    CHECK(platform.GetSurfaceHeight() == 91);
    CHECK(platform.GetInstanceExtensions().empty());
    CHECK(platform.GetDeviceExtensions().empty());
    CHECK_FALSE(platform.SetRelativeMouseMode(true));
    CHECK(platform.SetRelativeMouseMode(false));
    CHECK_FALSE(platform.PrefersTouchInput());
}

TEST_CASE("Headless file search preserves previous bytes on failure", "[application][headless]")
{
    namespace fs = std::filesystem;
    FileSystem files;
    REQUIRE(files.Init());
    const fs::path name   = "spark-test-headless-file.tmp";
    const auto     shared = fs::path("assets") / name;
    REQUIRE_FALSE(fs::exists(name));
    REQUIRE_FALSE(fs::exists(shared));
    fs::create_directories(shared.parent_path());
    std::ofstream(shared) << "b";
    std::ofstream(name) << "a";
    std::vector<uint8_t> bytes;
    REQUIRE(files.ReadFile(name.string().c_str(), bytes));
    CHECK(bytes == std::vector<uint8_t>{'a'});
    std::ofstream(name).close();
    REQUIRE(files.ReadFile(name.string().c_str(), bytes));
    CHECK(bytes.empty());
    fs::remove(name);
    REQUIRE(files.ReadFile(name.string().c_str(), bytes));
    CHECK(bytes == std::vector<uint8_t>{'b'});
    fs::remove(shared);
    CHECK_FALSE(files.ReadFile(name.string().c_str(), bytes));
    CHECK_FALSE(files.ReadFile("", bytes));
    CHECK(bytes == std::vector<uint8_t>{'b'});
}

namespace {
class CaptureApp final : public Application
{
public:
    uint32_t                                      frames  = 0;
    double                                        elapsed = 0;
    std::unique_ptr<spark::render::ImGuiPlatform> ui;

    bool PrepareFrame() override { return frames != 0 || CreateImGuiPlatform(*this, ui); }

    bool RenderFrame(double, double elapsedTime) override
    {
        auto& device = GetWSI().GetDevice();
        auto  cmd    = device.AllocateCommandBuffer();
        auto  pass   = device.GetBackbufferRenderPassInfo(spark::rhi::BackbufferRenderPassType::ColorOnly);
        if(!cmd || !cmd->BeginRenderPass(pass))
            return false;
        cmd->EndRenderPass();
        elapsed = elapsedTime;
        ++frames;
        return device.Submit(cmd);
    }
};
}  // namespace

TEST_CASE("Offscreen capture stops on the requested application frame", "[application][headless][vulkan]")
{
    const std::filesystem::path png = "spark capture test.png";
    REQUIRE_FALSE(std::filesystem::exists(png));
    CaptureApp               app;
    std::vector<std::string> args{"sample", "--width",  "67",         "--height",
                                  "32",     "--output", png.string(), "--capture-frame"};
    SECTION("first frame, scene only")
    {
        args.emplace_back("1");
    }
    SECTION("past the frame slots, UI enabled")
    {
        args.emplace_back("5");
        args.emplace_back("--ui");
    }
    std::vector<char*> argv;
    for(auto& arg : args)
        argv.push_back(arg.data());
    REQUIRE(app.Run(static_cast<int>(argv.size()), argv.data()));
    CHECK(std::filesystem::file_size(png) > 0);
    std::filesystem::remove(png);
    const bool withUi = args.back() == "--ui";
    CHECK(app.frames == (withUi ? 5U : 1U));
    CHECK(app.elapsed == (withUi ? 4.0 / 60.0 : 0.0));
    CHECK(bool(app.ui) == withUi);
}
