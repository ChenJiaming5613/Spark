#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace spark::application {

enum class WSIPlatformType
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

// SPARK_RUN_CONFIG overrides the platform-specific default location.
std::filesystem::path ResolveRunConfigPath();

// Parses a JSON document. baseDir is used to resolve a relative output path.
bool ParseRunConfig(std::string_view             json,
                    const std::filesystem::path& baseDir,
                    uint32_t                     defaultWidth,
                    uint32_t                     defaultHeight,
                    RunConfig&                   outConfig,
                    std::string&                 outError);

// Loads and parses a config file. A missing default file is not an error and
// leaves outConfig at its defaults; a missing explicit file is an error.
bool LoadRunConfig(const std::filesystem::path& file,
                   bool                         explicitPath,
                   uint32_t                     defaultWidth,
                   uint32_t                     defaultHeight,
                   RunConfig&                   outConfig,
                   std::string&                 outError);

}  // namespace spark::application
