#pragma once
#include <cstdint>
#include <volk.h>

namespace spark::render {
enum class TextureSizeMode : uint8_t
{
    Absolute,
    BackbufferRelative,
    RenderRelative
};

struct RenderGraphTextureDesc
{
    TextureSizeMode sizeMode = TextureSizeMode::BackbufferRelative;
    float           width    = 1.f;
    float           height   = 1.f;
    VkFormat        format   = VK_FORMAT_UNDEFINED;
};

struct BackbufferInfo
{
    VkExtent2D extent{};
    VkFormat   format = VK_FORMAT_UNDEFINED;
    VkExtent2D renderExtent{};
};

struct CompiledTextureInfo
{
    uint32_t          index;
    VkExtent2D        extent;
    VkFormat          format;
    VkImageUsageFlags usage;
    bool              backbuffer;
};
}  // namespace spark::render
