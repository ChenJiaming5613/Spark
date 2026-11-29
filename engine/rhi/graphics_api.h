#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace spark::rhi {

enum class GraphicsAPI
{
    Unknown,
    Vulkan,
    D3D12,
};

struct Version
{
    uint16_t major = 1;
    uint16_t minor = 1;
    uint16_t patch = 0;
};

struct VulkanContextDesc
{
    Version apiVersion{1, 1, 0};

    bool enableValidation = false;
    bool enableDebugUtils = false;

    std::vector<std::string> instanceExtensions;
    std::vector<std::string> deviceExtensions;

    // Optional: spark::rhi::vk::IWSI*.
    // Kept as void* so the common header has no Vulkan dependency.
    void* wsi = nullptr;
};

enum class D3D12FeatureLevel
{
    Level_11_0,
    Level_12_0,
    Level_12_1,
    Level_12_2,
};

struct D3D12ContextDesc
{
    D3D12FeatureLevel featureLevel = D3D12FeatureLevel::Level_12_0;

    bool enableDebugLayer    = false;
    bool enableGpuValidation = false;
    bool enableDred          = false;

    std::string agilitySdkPath;

    std::vector<std::string> requestedOptionalFeatures;
};

struct ContextDesc
{
    GraphicsAPI api = GraphicsAPI::Vulkan;

    std::variant<VulkanContextDesc, D3D12ContextDesc> backendDesc = VulkanContextDesc{};
};

}  // namespace spark::rhi
