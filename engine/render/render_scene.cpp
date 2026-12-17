#include <cstring>
#include <limits>

#include "render_scene.h"
#include "render_system.h"
#include "base/log.h"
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
        if(geometry->vertices.empty() || geometry->indices.empty())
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
    for(uint32_t i = 0; i < storage.GetTextureCount(); ++i)
    {
        const auto& t = *storage.GetTexture({i});
        if(!next->m_textures.emplace_back(
               UploadImage(t.width, t.height, t.pixels,
                           t.colorSpace == scene::TextureColorSpace::SRGB ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM)))
            return false;
    }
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
        constexpr uint8_t white[]{255, 255, 255, 255};
        m_whiteTexture = UploadImage(1, 1, white, VK_FORMAT_R8G8B8A8_SRGB);
        if(!m_whiteTexture)
            return false;
    }
    if(!m_flatNormalTexture)
    {
        constexpr uint8_t normal[]{128, 128, 255, 255};
        m_flatNormalTexture = UploadImage(1, 1, normal, VK_FORMAT_R8G8B8A8_UNORM);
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
        const auto&       material = i == count - 1 ? defaultMaterial : *storage.GetMaterial({uint32_t(i)});
        const auto        offset   = uint32_t(i * stride);
        const MaterialGpu gpu{material.baseColorFactor,
                              material.emissiveFactor,
                              material.metallicFactor,
                              material.roughnessFactor,
                              material.normalScale,
                              material.occlusionStrength,
                              material.normalTexture.IsValid() ? 1u : 0u};
        std::memcpy(bytes.data() + offset, &gpu, sizeof(gpu));
        auto set = m_device->AllocateDescriptorSet(*m_pipelineLayout->GetDescriptorSetLayout(1));
        if(!set)
            return false;
        for(uint32_t slot = 0; slot < scene::MaterialData::textures.size(); ++slot)
        {
            const auto id = material.*scene::MaterialData::textures[slot];
            const auto& image = id.IsValid() ? target.m_textures[id.index] : (slot == 2 ? m_flatNormalTexture : m_whiteTexture);
            if(!set->WriteCombinedImageSampler(slot, image->GetView(), *m_sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL))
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
    if(!cmd || !cmd->CopyBuffer(*staging, *target.m_materialBuffer, 0, 0, bytes.size())
       || !cmd->BufferBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                              VK_ACCESS_SHADER_READ_BIT, *target.m_materialBuffer, 0, bytes.size()))
        return false;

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

rhi::ImageHandle RenderSystem::UploadImage(uint32_t width, uint32_t height, std::span<const uint8_t> pixels, VkFormat format)
{
    auto staging = m_device->CreateBuffer({pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    if(!staging || !staging->WriteHostData(0, std::as_bytes(pixels)))
        return {};
    auto image = m_device->CreateImage(
        {.format = format, .extent = {width, height}, .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT});
    if(!image)
        return {};
    auto                              cmd = m_device->AllocateCommandBuffer();
    constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    const VkBufferImageCopy copy{.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {width, height, 1}};
    if(!cmd
       || !cmd->ImageBarrier(*image, {.srcStageMask     = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                      .dstStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                      .dstAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                                      .oldLayout        = VK_IMAGE_LAYOUT_UNDEFINED,
                                      .newLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                      .subresourceRange = range})
       || !cmd->CopyBufferToImage(*staging, *image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, copy)
       || !cmd->ImageBarrier(*image, {.srcStageMask     = VK_PIPELINE_STAGE_TRANSFER_BIT,
                                      .srcAccessMask    = VK_ACCESS_TRANSFER_WRITE_BIT,
                                      .dstStageMask     = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                      .dstAccessMask    = VK_ACCESS_SHADER_READ_BIT,
                                      .oldLayout        = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                      .newLayout        = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                      .subresourceRange = range}))
        return {};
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
