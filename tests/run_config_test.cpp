#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <string>
#include "application/run_config.h"

using namespace spark::application;

namespace {

bool Parse(std::string_view text, RunConfig& config, std::string& error)
{
    return ParseRunConfig(text, std::filesystem::path("C:/configs"), 640, 480, config, error);
}

}  // namespace

TEST_CASE("run config defaults to SDL3 window", "[application][config]")
{
    RunConfig   config;
    std::string error;
    REQUIRE(Parse("{}", config, error));
    CHECK(config.wsiPlatformType == WSIPlatformType::SDL3);
    CHECK(config.width == 640);
    CHECK(config.height == 480);
    CHECK(config.captureFrameId == 0);
    CHECK(config.path.empty());
}

TEST_CASE("run config accepts comments and partial size override", "[application][config]")
{
    RunConfig   config;
    std::string error;
    REQUIRE(Parse(R"({
        // headless output
        "wsiPlatformType": "Headless",
        "width": 800,
        "captureFrameId": 3,
        "path": "shots/frame.png"
    })",
                  config, error));
    CHECK(config.wsiPlatformType == WSIPlatformType::Headless);
    CHECK(config.width == 800);
    CHECK(config.height == 480);
    CHECK(config.captureFrameId == 3);
    CHECK(config.path == std::filesystem::path("C:/configs/shots/frame.png"));
}

TEST_CASE("run config rejects invalid platform type", "[application][config]")
{
    RunConfig   config;
    std::string error;
    CHECK_FALSE(Parse(R"({"wsiPlatformType":"window"})", config, error));
    CHECK(error.find("wsiPlatformType") != std::string::npos);
}

TEST_CASE("run config rejects invalid capture frame ids", "[application][config]")
{
    RunConfig   config;
    std::string error;
    CHECK_FALSE(Parse(R"({"wsiPlatformType":"Headless","captureFrameId":0,"path":"x.png"})", config, error));
    CHECK_FALSE(Parse(R"({"wsiPlatformType":"Headless","captureFrameId":-1,"path":"x.png"})", config, error));
    CHECK_FALSE(Parse(R"({"wsiPlatformType":"Headless","captureFrameId":1.5,"path":"x.png"})", config, error));
    CHECK_FALSE(Parse(R"({"wsiPlatformType":"Headless","captureFrameId":"2","path":"x.png"})", config, error));
}

TEST_CASE("run config requires fields in headless mode", "[application][config]")
{
    RunConfig   config;
    std::string error;
    CHECK_FALSE(Parse(R"({"wsiPlatformType":"Headless"})", config, error));
    CHECK_FALSE(Parse(R"({"wsiPlatformType":"Headless","captureFrameId":2})", config, error));
}

TEST_CASE("run config rejects unknown fields and wrong types", "[application][config]")
{
    RunConfig   config;
    std::string error;
    CHECK_FALSE(Parse(R"({"presentMode":"png"})", config, error));
    CHECK_FALSE(Parse(R"({"width":"800"})", config, error));
    CHECK_FALSE(Parse(R"({"width":0})", config, error));
    CHECK_FALSE(Parse(R"({"width":true})", config, error));
}

TEST_CASE("window mode ignores capture fields but still validates their types", "[application][config]")
{
    RunConfig   config;
    std::string error;
    REQUIRE(Parse(R"({"captureFrameId":9,"path":"ignored.png"})", config, error));
    CHECK(config.wsiPlatformType == WSIPlatformType::SDL3);
    CHECK(config.captureFrameId == 9);
}
