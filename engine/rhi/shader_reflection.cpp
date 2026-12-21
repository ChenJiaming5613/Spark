#include "shader_reflection.h"

#include <algorithm>
#include <string>
#include <spirv_reflect.h>
#include "base/log.h"
#include "descriptor_set.h"

namespace spark::rhi {

namespace {

constexpr uint32_t kMaxBindingIndex = 64;

struct ReflectModuleGuard
{
    SpvReflectShaderModule module{};
    bool                   created = false;

    ~ReflectModuleGuard()
    {
        if(created)
            spvReflectDestroyShaderModule(&module);
    }
};

bool MapShaderStage(SpvReflectShaderStageFlagBits stage, VkShaderStageFlagBits& outStage)
{
    switch(stage)
    {
        case SPV_REFLECT_SHADER_STAGE_VERTEX_BIT:
            outStage = VK_SHADER_STAGE_VERTEX_BIT;
            return true;
        case SPV_REFLECT_SHADER_STAGE_FRAGMENT_BIT:
            outStage = VK_SHADER_STAGE_FRAGMENT_BIT;
            return true;
        case SPV_REFLECT_SHADER_STAGE_COMPUTE_BIT:
            outStage = VK_SHADER_STAGE_COMPUTE_BIT;
            return true;
        case SPV_REFLECT_SHADER_STAGE_GEOMETRY_BIT:
            outStage = VK_SHADER_STAGE_GEOMETRY_BIT;
            return true;
        case SPV_REFLECT_SHADER_STAGE_TESSELLATION_CONTROL_BIT:
            outStage = VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;
            return true;
        case SPV_REFLECT_SHADER_STAGE_TESSELLATION_EVALUATION_BIT:
            outStage = VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;
            return true;
        default:
            return false;
    }
}

bool MapDescriptorType(SpvReflectDescriptorType type, VkDescriptorType& outType)
{
    switch(type)
    {
        case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLER:
            outType = VK_DESCRIPTOR_TYPE_SAMPLER;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
            outType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
            outType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_IMAGE:
            outType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
            outType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
            outType = VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
            outType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER:
            outType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC:
            outType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC:
            outType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;
            return true;
        case SPV_REFLECT_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
            outType = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
            return true;
        default:
            return false;
    }
}

bool MergeSetBindings(std::vector<std::vector<VkDescriptorSetLayoutBinding>>& targetSets,
                      uint32_t                                                setIndex,
                      const VkDescriptorSetLayoutBinding&                     binding)
{
    if(setIndex >= MaxDescriptorSetCount)
    {
        SPARK_LOG_ERROR("Reflected descriptor set {} exceeds MaxDescriptorSetCount ({}).", setIndex, MaxDescriptorSetCount);
        return false;
    }
    if(binding.binding >= kMaxBindingIndex)
    {
        SPARK_LOG_ERROR("Reflected descriptor binding ({}, {}) exceeds maximum binding index {}.", setIndex,
                        binding.binding, kMaxBindingIndex - 1);
        return false;
    }
    if(binding.descriptorCount == 0)
    {
        SPARK_LOG_ERROR("Reflected descriptor binding ({}, {}) has unsupported zero/runtime descriptor count.",
                        setIndex, binding.binding);
        return false;
    }

    if(targetSets.size() <= setIndex)
        targetSets.resize(setIndex + 1);

    auto& dstBindings = targetSets[setIndex];
    const auto it = std::find_if(dstBindings.begin(), dstBindings.end(), [&](const VkDescriptorSetLayoutBinding& existing) {
        return existing.binding == binding.binding;
    });
    if(it == dstBindings.end())
    {
        dstBindings.push_back(binding);
        return true;
    }

    if(it->descriptorType != binding.descriptorType || it->descriptorCount != binding.descriptorCount)
    {
        SPARK_LOG_ERROR("Descriptor binding ({}, {}) conflicts across shader stages (type {} vs {}, count {} vs {}).",
                        setIndex, binding.binding, static_cast<int>(it->descriptorType),
                        static_cast<int>(binding.descriptorType), it->descriptorCount, binding.descriptorCount);
        return false;
    }

    it->stageFlags |= binding.stageFlags;
    return true;
}

void SortSetBindings(std::vector<std::vector<VkDescriptorSetLayoutBinding>>& sets)
{
    for(auto& bindings : sets)
    {
        std::sort(bindings.begin(), bindings.end(), [](const VkDescriptorSetLayoutBinding& a, const VkDescriptorSetLayoutBinding& b) {
            return a.binding < b.binding;
        });
    }
}

}  // namespace

bool ReflectShader(const ShaderStageInfo& stage, ShaderReflection& outReflection)
{
    if(stage.spirv.size() < 5 || stage.spirv[0] != 0x07230203U || stage.entryPoint.empty())
    {
        SPARK_LOG_ERROR("Invalid SPIR-V or empty entry point for shader reflection.");
        return false;
    }

    ReflectModuleGuard     guard;
    const SpvReflectResult createResult =
        spvReflectCreateShaderModule(stage.spirv.size() * sizeof(uint32_t), stage.spirv.data(), &guard.module);
    if(createResult != SPV_REFLECT_RESULT_SUCCESS)
    {
        SPARK_LOG_ERROR("spvReflectCreateShaderModule failed ({}).", static_cast<int>(createResult));
        return false;
    }
    guard.created = true;

    const std::string           entryName(stage.entryPoint);
    const SpvReflectEntryPoint* entry = spvReflectGetEntryPoint(&guard.module, entryName.c_str());
    if(entry == nullptr)
    {
        SPARK_LOG_ERROR("Shader entry point '{}' not found in SPIR-V module.", entryName);
        return false;
    }

    VkShaderStageFlagBits vkStage = VK_SHADER_STAGE_VERTEX_BIT;
    if(!MapShaderStage(entry->shader_stage, vkStage))
    {
        SPARK_LOG_ERROR("Unsupported reflected shader stage ({}) for entry point '{}'.",
                        static_cast<int>(entry->shader_stage), entryName);
        return false;
    }

    ShaderReflection result;
    result.stages = vkStage;

    uint32_t setCount = 0;
    if(spvReflectEnumerateEntryPointDescriptorSets(&guard.module, entryName.c_str(), &setCount, nullptr) != SPV_REFLECT_RESULT_SUCCESS)
    {
        SPARK_LOG_ERROR("Failed to enumerate descriptor sets for entry point '{}'.", entryName);
        return false;
    }
    if(setCount > 0)
    {
        std::vector<SpvReflectDescriptorSet*> sets(setCount);
        if(spvReflectEnumerateEntryPointDescriptorSets(&guard.module, entryName.c_str(), &setCount, sets.data()) != SPV_REFLECT_RESULT_SUCCESS)
        {
            SPARK_LOG_ERROR("Failed to read descriptor sets for entry point '{}'.", entryName);
            return false;
        }
        for(const SpvReflectDescriptorSet* set : sets)
        {
            if(set == nullptr)
                continue;
            for(uint32_t i = 0; i < set->binding_count; ++i)
            {
                const SpvReflectDescriptorBinding* b = set->bindings[i];
                if(b == nullptr)
                    continue;
                VkDescriptorType vkType = VK_DESCRIPTOR_TYPE_MAX_ENUM;
                if(!MapDescriptorType(b->descriptor_type, vkType))
                {
                    SPARK_LOG_ERROR("Unsupported descriptor type ({}) at ({}, {}).",
                                    static_cast<int>(b->descriptor_type), set->set, b->binding);
                    return false;
                }
                const VkDescriptorSetLayoutBinding vkBinding{
                    .binding            = b->binding,
                    .descriptorType     = vkType,
                    .descriptorCount    = b->count,
                    .stageFlags         = static_cast<VkShaderStageFlags>(vkStage),
                    .pImmutableSamplers = nullptr,
                };
                if(!MergeSetBindings(result.setBindings, set->set, vkBinding))
                    return false;
            }
        }
    }
    SortSetBindings(result.setBindings);

    uint32_t pushCount = 0;
    if(spvReflectEnumerateEntryPointPushConstantBlocks(&guard.module, entryName.c_str(), &pushCount, nullptr) != SPV_REFLECT_RESULT_SUCCESS)
    {
        SPARK_LOG_ERROR("Failed to enumerate push constants for entry point '{}'.", entryName);
        return false;
    }
    if(pushCount > 0)
    {
        std::vector<SpvReflectBlockVariable*> blocks(pushCount);
        if(spvReflectEnumerateEntryPointPushConstantBlocks(&guard.module, entryName.c_str(), &pushCount, blocks.data()) != SPV_REFLECT_RESULT_SUCCESS)
        {
            SPARK_LOG_ERROR("Failed to read push constants for entry point '{}'.", entryName);
            return false;
        }
        uint32_t maxEnd = 0;
        for(const SpvReflectBlockVariable* block : blocks)
        {
            if(block == nullptr || block->size == 0)
                continue;
            const uint32_t end = (block->offset + block->size + 3U) & ~3U;
            maxEnd             = std::max(maxEnd, end);
        }
        if(maxEnd > 0)
        {
            result.pushConstantRanges.push_back({
                .stageFlags = static_cast<VkShaderStageFlags>(vkStage),
                .offset     = 0,
                .size       = maxEnd,
            });
        }
    }

    if(vkStage == VK_SHADER_STAGE_VERTEX_BIT)
    {
        for(uint32_t i = 0; i < entry->input_variable_count; ++i)
        {
            const SpvReflectInterfaceVariable* var = entry->input_variables[i];
            if(var == nullptr || var->built_in != -1 || (var->decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN) != 0)
                continue;
            if(var->location < 32)
                result.vertexInputMask |= (1U << var->location);
        }
    }
    else if(vkStage == VK_SHADER_STAGE_FRAGMENT_BIT)
    {
        for(uint32_t i = 0; i < entry->output_variable_count; ++i)
        {
            const SpvReflectInterfaceVariable* var = entry->output_variables[i];
            if(var == nullptr || var->built_in != -1 || (var->decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN) != 0)
                continue;
            if(var->location < 32)
                result.fragmentOutputMask |= (1U << var->location);
        }
    }

    outReflection = std::move(result);
    return true;
}

bool ReflectProgram(std::span<const ShaderStageInfo> stages, ShaderReflection& outReflection)
{
    if(stages.empty())
    {
        SPARK_LOG_ERROR("Cannot reflect program with zero shader stages.");
        return false;
    }

    ShaderReflection    combined;
    VkPushConstantRange mergedPush{};

    for(const ShaderStageInfo& stageInfo : stages)
    {
        ShaderReflection stageReflection;
        if(!ReflectShader(stageInfo, stageReflection))
            return false;

        if((combined.stages & stageReflection.stages) != 0)
        {
            SPARK_LOG_ERROR("Duplicate shader stage ({}) in ReflectProgram.", static_cast<uint32_t>(stageReflection.stages));
            return false;
        }
        combined.stages |= stageReflection.stages;
        combined.vertexInputMask |= stageReflection.vertexInputMask;
        combined.fragmentOutputMask |= stageReflection.fragmentOutputMask;

        for(uint32_t setIndex = 0; setIndex < stageReflection.setBindings.size(); ++setIndex)
        {
            for(const VkDescriptorSetLayoutBinding& binding : stageReflection.setBindings[setIndex])
            {
                if(!MergeSetBindings(combined.setBindings, setIndex, binding))
                    return false;
            }
        }

        for(const VkPushConstantRange& range : stageReflection.pushConstantRanges)
        {
            mergedPush.stageFlags |= range.stageFlags;
            mergedPush.size = std::max(mergedPush.size, range.offset + range.size);
        }
    }

    SortSetBindings(combined.setBindings);
    if(mergedPush.size > 0)
    {
        mergedPush.offset = 0;
        combined.pushConstantRanges.push_back(mergedPush);
    }

    outReflection = std::move(combined);
    return true;
}

}  // namespace spark::rhi
