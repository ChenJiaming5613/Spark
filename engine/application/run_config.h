#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace spark::application {

enum class WSIPlatformType : uint8_t
{
    SDL3,
    Headless,
};

struct RunConfig
{
    WSIPlatformType       wsiPlatformType = WSIPlatformType::SDL3;
    uint32_t              width{};
    uint32_t              height{};
    uint64_t              captureFrameId{};
    std::filesystem::path path;
};

void LoadDefaultRunConfig(uint32_t defaultWidth, uint32_t defaultHeight, RunConfig& outConfig);

std::filesystem::path ResolveRunConfigPath();

bool ParseRunConfig(std::string_view             json,
                    const std::filesystem::path& baseDir,
                    uint32_t                     defaultWidth,
                    uint32_t                     defaultHeight,
                    RunConfig&                   outConfig,
                    std::string&                 outError);

bool LoadRunConfig(const std::filesystem::path& file, uint32_t defaultWidth, uint32_t defaultHeight, RunConfig& outConfig, std::string& outError);

}  // namespace spark::application
