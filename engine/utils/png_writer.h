#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

namespace spark::utils {

// Writes a top-row-first RGBA8 surface as PNG. Set bgra when the source bytes
// are BGRA8; alpha is forced to 255 and no gamma conversion is performed.
bool WritePng(const std::filesystem::path& path,
              uint32_t                     width,
              uint32_t                     height,
              uint32_t                     rowPitch,
              bool                         bgra,
              std::span<const std::byte>   bytes,
              std::string&                 outError);

}  // namespace spark::utils
