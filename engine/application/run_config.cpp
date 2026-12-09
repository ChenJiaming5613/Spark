#include "run_config.h"
#include "utils/json_helpers.h"
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

#ifdef __ANDROID__
#include <SDL3/SDL_filesystem.h>
#endif

namespace spark::application {
namespace {

void Fail(std::string& outError, std::string message)
{
    outError = std::move(message);
}

}  // namespace

std::filesystem::path ResolveRunConfigPath()
{
    if(const char* explicitPath = std::getenv("SPARK_RUN_CONFIG"))
    {
        if(*explicitPath != '\0')
            return std::filesystem::path(explicitPath);
    }

#ifdef __ANDROID__
    char* prefPath = SDL_GetPrefPath("Spark", "Spark");
    if(prefPath == nullptr)
        return "spark.run.json";
    std::filesystem::path result = std::filesystem::path(prefPath) / "spark.run.json";
    SDL_free(prefPath);
    return result;
#else
    return "spark.run.json";
#endif
}

bool ParseRunConfig(std::string_view             jsonText,
                    const std::filesystem::path& baseDir,
                    uint32_t                     defaultWidth,
                    uint32_t                     defaultHeight,
                    RunConfig&                   outConfig,
                    std::string&                 outError)
{
    outConfig        = RunConfig{};
    outConfig.width  = defaultWidth;
    outConfig.height = defaultHeight;

    utils::Json document;
    if(!utils::Parse(jsonText, document, outError))
        return false;

    if(!document.is_object())
    {
        Fail(outError, "root value must be a JSON object");
        return false;
    }

    for(auto it = document.begin(); it != document.end(); ++it)
    {
        const std::string& key   = it.key();
        const utils::Json& value = it.value();

        if(key == "wsiPlatformType")
        {
            std::string type;
            if(!utils::ReadNonEmptyString(value, type))
            {
                Fail(outError, "wsiPlatformType must be the string \"SDL3\" or \"Headless\"");
                return false;
            }
            if(type == "SDL3")
                outConfig.wsiPlatformType = WSIPlatformType::SDL3;
            else if(type == "Headless")
                outConfig.wsiPlatformType = WSIPlatformType::Headless;
            else
            {
                Fail(outError, "wsiPlatformType must be \"SDL3\" or \"Headless\", got \"" + type + "\"");
                return false;
            }
        }
        else if(key == "width" || key == "height")
        {
            uint32_t number = 0;
            if(!utils::ReadUint32(value, number) || number == 0)
            {
                Fail(outError, key + " must be a positive integer representable as uint32");
                return false;
            }
            if(key == "width")
                outConfig.width = number;
            else
                outConfig.height = number;
        }
        else if(key == "captureFrameId")
        {
            if(!utils::ReadUint64(value, outConfig.captureFrameId) || outConfig.captureFrameId == 0)
            {
                Fail(outError, "captureFrameId must be a positive integer of 1 or greater");
                return false;
            }
        }
        else if(key == "path")
        {
            std::string path;
            if(!utils::ReadNonEmptyString(value, path))
            {
                Fail(outError, "path must be a non-empty string");
                return false;
            }
            outConfig.path = std::move(path);
        }
        else
        {
            Fail(outError, "unknown field \"" + key + "\"");
            return false;
        }
    }

    if(outConfig.wsiPlatformType == WSIPlatformType::Headless)
    {
        if(outConfig.captureFrameId == 0)
        {
            Fail(outError, "captureFrameId is required in Headless mode");
            return false;
        }
        if(outConfig.path.empty())
        {
            Fail(outError, "path is required in Headless mode");
            return false;
        }
    }

    if(!outConfig.path.empty() && outConfig.path.is_relative())
        outConfig.path = baseDir / outConfig.path;

    return true;
}

bool LoadRunConfig(const std::filesystem::path& file,
                   bool                         explicitPath,
                   uint32_t                     defaultWidth,
                   uint32_t                     defaultHeight,
                   RunConfig&                   outConfig,
                   std::string&                 outError)
{
    outConfig        = RunConfig{};
    outConfig.width  = defaultWidth;
    outConfig.height = defaultHeight;

    std::error_code ec;
    if(!std::filesystem::exists(file, ec))
    {
        if(!explicitPath)
            return true;
        Fail(outError, "config file not found: " + file.string());
        return false;
    }

    std::ifstream stream(file, std::ios::binary);
    if(!stream)
    {
        Fail(outError, "cannot read config file: " + file.string());
        return false;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();

    std::filesystem::path baseDir = file.parent_path();
    if(baseDir.empty())
        baseDir = std::filesystem::current_path();
    return ParseRunConfig(buffer.str(), baseDir, defaultWidth, defaultHeight, outConfig, outError);
}

}  // namespace spark::application
