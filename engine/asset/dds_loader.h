#pragma once

#include <cstdint>
#include <span>

#include "scene/resource_data.h"

namespace spark::asset {

[[nodiscard]] bool IsDDS(std::span<const uint8_t> bytes);

// Decodes a 2D non-array DDS texture (including mipmaps) into `out`.
// Leaves `out.name` and `out.colorSpace` untouched for the caller to assign.
[[nodiscard]] bool DecodeDDS(std::span<const uint8_t> bytes, scene::TextureData& out);

}  // namespace spark::asset
