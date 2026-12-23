#include <algorithm>
#include <cstring>
#include <limits>

#include "bc7_decoder.h"
#include "render_scene.h"
#include "render_system.h"
#include "base/log.h"
#include "profiler/profiler.h"
#include "rhi/device.h"
#include "rhi/command_buffer.h"
#include "rhi/fence.h"

namespace spark::render {
RenderScene::RenderScene(scene::Scene& source)
    : m_scene(source)
    , m_meshQuery(source.GetWorld()
                      .query_builder<const scene::WorldTransformComponent, const scene::StaticMeshComponent>()
                      .cached()
                      .build())
    , m_lightQuery(source.GetWorld()
                       .query_builder<const scene::WorldTransformComponent, const scene::DirectionalLightComponent>()
                       .cached()
                       .build())
{
}

namespace {
rhi::SamplerCreateInfo ToRhiSamplerCreateInfo(const scene::SamplerData& sampler)
{
    const auto toFilter = [](scene::TextureFilter filter) {
        return filter == scene::TextureFilter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    };
    const auto toWrap = [](scene::TextureWrapMode wrap) {
        switch(wrap)
        {
            case scene::TextureWrapMode::MirroredRepeat:
                return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
            case scene::TextureWrapMode::ClampToEdge:
                return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            case scene::TextureWrapMode::Repeat:
            default:
                return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        }
    };

    const bool useMipmaps = sampler.mipmapMode != scene::TextureMipmapMode::None;
    return {
        .minFilter = toFilter(sampler.minFilter),
        .magFilter = toFilter(sampler.magFilter),
        .mipmapMode = sampler.mipmapMode == scene::TextureMipmapMode::Linear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = toWrap(sampler.wrapU),
        .addressModeV = toWrap(sampler.wrapV),
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .mipLodBias   = 0.0F,
        .minLod       = 0.0F,
        .maxLod       = useMipmaps ? VK_LOD_CLAMP_NONE : 0.0F,
    };
}

bool CanLoad(const scene::ResourceStorage& storage)
{
    // ResourceStorage validates references on insertion. CPU payloads may
    // subsequently be released while the scene remains loaded.
    for(uint32_t i = 0; i < storage.GetTextureCount(); ++i)
        if(storage.GetTexture({i})->pixels.empty())
            return false;
    for(uint32_t i = 0; i < storage.GetGeometryCount(); ++i)
    {
        const auto* geometry = storage.GetGeometry({i});
        if(geometry->positions.empty() || geometry->indices.empty())
            return false;
    }
    return true;
}
}  // namespace

const scene::Scene* RenderSystem::GetLoadedScene() const
{
    return m_renderScene ? &m_renderScene->m_scene : nullptr;
}

bool RenderSystem::UnloadScene()
{
    if(!m_renderScene)
        return true;
    m_device->WaitIdle();
    m_renderScene.reset();
    return true;
}

bool RenderSystem::LoadScene(scene::Scene& source)
{
    SPARK_PROFILE_SCOPE("RenderSystem::LoadScene");
    if(!m_device || m_failedStaging)
        return false;
    if(GetLoadedScene() == &source)
        return true;
    const auto& storage = source.GetResourceStorage();
    if(!CanLoad(storage))
    {
        SPARK_LOG_ERROR("Cannot load scene with missing CPU data.");
        return false;
    }
    if(!UnloadScene())
        return false;
    auto next = std::make_unique<RenderScene>(source);
    if(!UploadGeometries(storage, next->m_geometries))
        return false;
    next->m_meshes.reserve(storage.GetMeshCount());
    for(uint32_t i = 0; i < storage.GetMeshCount(); ++i)
    {
        const auto& mesh = *storage.GetMesh({i});
        next->m_meshes.push_back({mesh.geometry.index, mesh.firstIndex, mesh.indexCount, mesh.vertexOffset});
    }
    std::vector<bool>        needsMipmaps(storage.GetTextureCount(), false);
    const scene::SamplerData defaultSamplerData{};
    for(uint32_t i = 0; i < storage.GetMaterialCount(); ++i)
    {
        const auto& material = *storage.GetMaterial({i});
        for(size_t slot = 0; slot < scene::MaterialData::textures.size(); ++slot)
        {
            const auto texId = material.*scene::MaterialData::textures[slot];
            if(!texId.IsValid())
                continue;
            const auto  samplerId   = material.*scene::MaterialData::samplers[slot];
            const auto& samplerData = samplerId.IsValid() ? *storage.GetSampler(samplerId) : defaultSamplerData;
            if(samplerData.mipmapMode != scene::TextureMipmapMode::None)
                needsMipmaps[texId.index] = true;
        }
    }

    uint32_t decodedBc7Count = 0;
    for(uint32_t i = 0; i < storage.GetTextureCount(); ++i)
    {
        const auto& t = *storage.GetTexture({i});
        if(t.format == scene::TextureFormat::BC7
           && !m_device->SupportsSampledImageFormat(
               t.colorSpace == scene::TextureColorSpace::SRGB ? VK_FORMAT_BC7_SRGB_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK))
        {
            ++decodedBc7Count;
        }
        if(!next->m_textures.emplace_back(UploadImage(t, needsMipmaps[i])))
            return false;
    }
    if(decodedBc7Count > 0U)
        SPARK_LOG_INFO("Device lacks BC7 support; software-decoded {} BC7 textures to RGBA8 (at most 512x512).", decodedBc7Count);
    if((!next->m_meshes.empty() || storage.GetMaterialCount()) && !BuildMaterials(*next, storage))
        return false;
    m_renderScene = std::move(next);
    return true;
}

bool RenderSystem::BuildMaterials(RenderScene& target, const scene::ResourceStorage& storage)
{
    if(!InitForwardResources())
        return false;
    if(!m_whiteTexture)
    {
        m_whiteTexture = UploadImage({"default_white", 1U, 1U, {255U, 255U, 255U, 255U}, scene::TextureColorSpace::SRGB}, false);
        if(!m_whiteTexture)
            return false;
    }
    if(!m_flatNormalTexture)
    {
        m_flatNormalTexture =
            UploadImage({"default_normal", 1U, 1U, {128U, 128U, 255U, 255U}, scene::TextureColorSpace::Linear}, false);
        if(!m_flatNormalTexture)
            return false;
    }

    const auto alignment = m_device->GetMinStorageBufferOffsetAlignment();
    if(alignment > UINT32_MAX)
        return false;
    const auto stride = (sizeof(MaterialGpu) + alignment - 1) / alignment * alignment;
    const auto count  = uint64_t(storage.GetMaterialCount()) + 1;
    if(count - 1 > UINT32_MAX / stride || count > SIZE_MAX / stride)
        return false;
    std::vector<std::byte>    bytes(size_t(count * stride));
    const scene::MaterialData defaultMaterial{};
    target.m_materials.reserve(size_t(count));
    for(uint64_t i = 0; i < count; ++i)
    {
        const auto&    material = i == count - 1 ? defaultMaterial : *storage.GetMaterial({uint32_t(i)});
        const auto     offset   = uint32_t(i * stride);
        const uint32_t flags =
            (material.normalTexture.IsValid() ? 1u : 0u) | (material.alphaMode == scene::AlphaMode::Mask ? 2u : 0u);
        const MaterialGpu gpu{material.baseColorFactor,
                              material.emissiveFactor,
                              material.metallicFactor,
                              material.roughnessFactor,
                              material.normalScale,
                              material.occlusionStrength,
                              flags,
                              material.alphaCutoff};
        std::memcpy(bytes.data() + offset, &gpu, sizeof(gpu));
        const auto* textureLayout = m_pipelineLayout->GetDescriptorSetLayout(1);
        auto        set           = m_device->AllocateDescriptorSet(*textureLayout);
        if(!set)
            return false;
        const scene::SamplerData defaultSamplerData{};
        for(uint32_t slot = 0; slot < scene::MaterialData::textures.size(); ++slot)
        {
            if(textureLayout->FindBinding(slot) == nullptr)
                continue;
            const auto  texId     = material.*scene::MaterialData::textures[slot];
            const auto  samplerId = material.*scene::MaterialData::samplers[slot];
            const auto& image =
                texId.IsValid() ? target.m_textures[texId.index] : (slot == 2 ? m_flatNormalTexture : m_whiteTexture);
            const rhi::Sampler* sampler = m_defaultSampler;
            if(texId.IsValid())
            {
                const auto& samplerData = samplerId.IsValid() ? *storage.GetSampler(samplerId) : defaultSamplerData;
                sampler                 = m_device->RequestSampler(ToRhiSamplerCreateInfo(samplerData));
            }
            if(!sampler || !set->WriteCombinedImageSampler(slot, image->GetView(), *sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL))
                return false;
        }
        target.m_materials.push_back({offset, std::move(set)});
    }
    auto staging = m_device->CreateBuffer({bytes.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    target.m_materialBuffer = m_device->CreateBuffer({bytes.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                                      rhi::BufferMemoryType::DeviceLocal});
    if(!staging || !target.m_materialBuffer || !staging->WriteHostData(0, bytes))
        return false;
    auto cmd = m_device->AllocateCommandBuffer();
    if(!cmd)
        return false;
    cmd->CopyBuffer(*staging, *target.m_materialBuffer, 0, 0, bytes.size());
    cmd->BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                       VK_ACCESS_SHADER_READ_BIT, *target.m_materialBuffer, 0, bytes.size());

    rhi::FenceHandle done;
    if(!m_device->Submit(cmd, &done) || !done || !done->WaitFence())
    {
        if(!cmd)
        {
            m_failedStaging        = std::move(staging);
            m_failedMaterialBuffer = std::move(target.m_materialBuffer);
        }
        return false;
    }
    for(const auto& frame : m_frames)
    {
        auto set = m_device->AllocateDescriptorSet(*m_pipelineLayout->GetDescriptorSetLayout(0));
        if(!set || !set->WriteUniformBuffer(0, *frame.view, 0, sizeof(ViewUniform))
           || !set->WriteStorageBuffer(1, *frame.lights, 0, frame.lights->GetSize())
           || !set->WriteDynamicStorageBuffer(2, *target.m_materialBuffer, 0, sizeof(MaterialGpu)))
            return false;
        target.m_viewSets.push_back(std::move(set));
    }
    return true;
}

namespace {
VkFormat ToVkTextureFormat(scene::TextureFormat format, scene::TextureColorSpace colorSpace)
{
    const bool srgb = colorSpace == scene::TextureColorSpace::SRGB;
    switch(format)
    {
        case scene::TextureFormat::RGBA8:
            return srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
        case scene::TextureFormat::BC1:
            return srgb ? VK_FORMAT_BC1_RGBA_SRGB_BLOCK : VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
        case scene::TextureFormat::BC3:
            return srgb ? VK_FORMAT_BC3_SRGB_BLOCK : VK_FORMAT_BC3_UNORM_BLOCK;
        case scene::TextureFormat::BC4:
            return srgb ? VK_FORMAT_UNDEFINED : VK_FORMAT_BC4_UNORM_BLOCK;
        case scene::TextureFormat::BC5:
            return srgb ? VK_FORMAT_UNDEFINED : VK_FORMAT_BC5_UNORM_BLOCK;
        case scene::TextureFormat::BC7:
            return srgb ? VK_FORMAT_BC7_SRGB_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK;
        default:
            return VK_FORMAT_UNDEFINED;
    }
}
}  // namespace

rhi::ImageHandle RenderSystem::UploadImage(const scene::TextureData& texture, bool generateMipmaps)
{
    if(!texture.IsValid())
        return {};

    const VkFormat vkFormat = ToVkTextureFormat(texture.format, texture.colorSpace);
    if(vkFormat == VK_FORMAT_UNDEFINED || !m_device->SupportsSampledImageFormat(vkFormat))
    {
        if(texture.format == scene::TextureFormat::BC7)
        {
            constexpr uint32_t kMaxDecodedBcExtent = 512U;
            uint32_t           level               = 0U;
            size_t             offset              = 0U;
            while(level + 1U < texture.mipLevels)
            {
                const uint32_t mipW = std::max(1U, texture.width >> level);
                const uint32_t mipH = std::max(1U, texture.height >> level);
                if(std::max(mipW, mipH) <= kMaxDecodedBcExtent)
                    break;
                offset += scene::CalcTextureMipByteSize(texture.width, texture.height, level, texture.format);
                ++level;
            }
            const uint32_t mipW   = std::max(1U, texture.width >> level);
            const uint32_t mipH   = std::max(1U, texture.height >> level);
            const size_t mipBytes = scene::CalcTextureMipByteSize(texture.width, texture.height, level, texture.format);
            if(offset + mipBytes <= texture.pixels.size())
            {
                scene::TextureData decoded{};
                decoded.name       = texture.name;
                decoded.width      = mipW;
                decoded.height     = mipH;
                decoded.mipLevels  = 1U;
                decoded.format     = scene::TextureFormat::RGBA8;
                decoded.colorSpace = texture.colorSpace;
                decoded.pixels = DecodeBc7(std::span<const uint8_t>(texture.pixels.data() + offset, mipBytes), mipW, mipH);
                return UploadImage(decoded, generateMipmaps || texture.mipLevels > 1U);
            }
        }
        SPARK_LOG_ERROR("Texture '{}' uses unsupported Vulkan format ({}).", texture.name, static_cast<int>(vkFormat));
        return {};
    }

    auto staging =
        m_device->CreateBuffer({texture.pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    if(!staging || !staging->WriteHostData(0, std::as_bytes(std::span<const uint8_t>(texture.pixels))))
        return {};

    const bool isCompressed = scene::IsCompressedTextureFormat(texture.format);
    bool genMips = generateMipmaps && texture.mipLevels == 1U && !isCompressed && (texture.width > 1U || texture.height > 1U);
    if(genMips && !m_device->SupportsLinearBlit(vkFormat))
    {
        SPARK_LOG_WARN("Format {} does not support linear blit; falling back to single mip level.", static_cast<int>(vkFormat));
        genMips = false;
    }

    const VkImageUsageFlags usage =
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | (genMips ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0U);
    auto image = m_device->CreateImage({
        .format    = vkFormat,
        .extent    = {texture.width, texture.height},
        .usage     = usage,
        .mipLevels = genMips ? 0U : texture.mipLevels,
    });
    if(!image)
        return {};

    auto cmd = m_device->AllocateCommandBuffer();
    if(!cmd)
        return {};

    const VkImageSubresourceRange uploadRange{VK_IMAGE_ASPECT_COLOR_BIT, 0, texture.mipLevels, 0, 1};
    const VkImageSubresourceRange allMipsRange{VK_IMAGE_ASPECT_COLOR_BIT, 0, image->GetMipLevels(), 0, 1};
    cmd->ImageBarrier(*image, {.srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                               .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                               .dstAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                               .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                               .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               .subresourceRange = uploadRange});

    VkDeviceSize offset = 0;
    for(uint32_t level = 0; level < texture.mipLevels; ++level)
    {
        const VkExtent2D        mipExtent = image->GetMipExtent(level);
        const VkBufferImageCopy copy{
            .bufferOffset     = offset,
            .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1},
            .imageExtent      = {mipExtent.width, mipExtent.height, 1},
        };
        cmd->CopyBufferToImage(*staging, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy);
        offset += scene::CalcTextureMipByteSize(texture.width, texture.height, level, texture.format);
    }

    if(genMips)
    {
        cmd->GenerateMipmaps(*image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        cmd->ImageBarrier(*image, {.srcStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                   .srcAccessMask    = VK_ACCESS_TRANSFER_READ_BIT,
                                   .dstStageMask     = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                   .dstAccessMask    = VK_ACCESS_SHADER_READ_BIT,
                                   .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                   .subresourceRange = allMipsRange});
    }
    else
    {
        cmd->ImageBarrier(*image, {.srcStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                   .srcAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                                   .dstStageMask     = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                   .dstAccessMask    = VK_ACCESS_SHADER_READ_BIT,
                                   .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                   .subresourceRange = allMipsRange});
    }

    rhi::FenceHandle done;
    if(!m_device->Submit(cmd, &done) || !done || !done->WaitFence())
    {
        if(!cmd)
        {
            m_failedStaging = std::move(staging);
            m_failedImage   = std::move(image);
        }
        SPARK_LOG_ERROR("Texture upload failed.");
        return {};
    }
    return image;
}
}  // namespace spark::render
