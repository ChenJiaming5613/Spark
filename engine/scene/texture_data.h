#pragma once
#include "resource_id.h"
#include <string>
#include <vector>
namespace spark::scene {
// Tightly packed RGBA8, in source row order. Pixels may be released after upload.
struct TextureData
{
    std::string          name;
    uint32_t             width  = 0;
    uint32_t             height = 0;
    std::vector<uint8_t> pixels;

    // Checks the CPU payload. Cross-resource references are validated in context.
    [[nodiscard]] bool IsValid() const;
};
}  // namespace spark::scene
