#pragma once
#include <cstdint>
namespace spark::scene {
inline constexpr uint32_t InvalidIndex = UINT32_MAX;
struct MeshID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const MeshID&) const = default;
};

struct TextureID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const TextureID&) const = default;
};

struct MaterialID
{
    uint32_t           index = InvalidIndex;
    [[nodiscard]] bool IsValid() const { return index != InvalidIndex; }
    bool               operator==(const MaterialID&) const = default;
};

}  // namespace spark::scene
