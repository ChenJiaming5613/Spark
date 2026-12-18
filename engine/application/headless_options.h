#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace spark::application {

struct HeadlessOptions
{
    uint32_t              width        = 0;
    uint32_t              height       = 0;
    uint64_t              captureFrame = 0;
    std::filesystem::path output;
    bool                  enableUi = false;
};

[[nodiscard]] bool ParseHeadlessOptions(int argc, char** argv, HeadlessOptions& out, std::string& error);

}  // namespace spark::application
