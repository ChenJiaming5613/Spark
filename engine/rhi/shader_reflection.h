#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>
#include <volk.h>

namespace spark::rhi {

struct ShaderStageInfo
{
    std::span<const uint32_t> spirv;
    std::string_view          entryPoint = "main";
};

struct ShaderReflection
{
    VkShaderStageFlags stages = 0;
    // Indexed by descriptor set number (0 .. maxSet); unused intermediate sets are empty vectors.
    // Bindings within each set are sorted by ascending binding index, with pImmutableSamplers == nullptr.
    std::vector<std::vector<VkDescriptorSetLayoutBinding>> setBindings;
    // Empty if no push constants are used; otherwise merged into a single range (offset = 0).
    std::vector<VkPushConstantRange> pushConstantRanges;
    uint32_t                         vertexInputMask    = 0;
    uint32_t                         fragmentOutputMask = 0;
};

struct DescriptorBindingOverride
{
    uint32_t         set            = 0;
    uint32_t         binding        = 0;
    VkDescriptorType descriptorType = VK_DESCRIPTOR_TYPE_MAX_ENUM;
};

[[nodiscard]] bool ReflectShader(const ShaderStageInfo& stage, ShaderReflection& outReflection);
[[nodiscard]] bool ReflectProgram(std::span<const ShaderStageInfo> stages, ShaderReflection& outReflection);

}  // namespace spark::rhi
