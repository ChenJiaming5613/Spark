#include "render_scene.h"
#include "render_system.h"
#include "base/log.h"
#include "rhi/device.h"
#include "rhi/command_buffer.h"
#include "rhi/fence.h"

namespace spark::render {
RenderScene::RenderScene(scene::Scene& source)
    : m_scene(source)
    , m_meshQuery(
          source.GetWorld().query_builder<const scene::WorldTransformComponent, const scene::MeshComponent>().cached().build())
{
}

namespace {
bool CanLoad(const scene::Scene& source)
{
    const auto& textures  = source.GetTextureStorage();
    const auto& materials = source.GetMaterialStorage();
    const auto& meshes    = source.GetMeshStorage();
    for(uint32_t i = 0; i < textures.GetTextureCount(); ++i)
        if(textures.GetTexture({i})->pixels.empty())
            return false;
    for(uint32_t i = 0; i < materials.GetMaterialCount(); ++i)
    {
        auto id = materials.GetMaterial({i})->baseColorTexture;
        if(id.IsValid() && !textures.GetTexture(id))
            return false;
    }
    for(uint32_t i = 0; i < meshes.GetMeshCount(); ++i)
    {
        const auto& mesh = meshes.GetMesh({i});
        if(mesh.vertices.empty() || mesh.indices.empty())
            return false;
        for(auto id : mesh.materials)
            if(id.IsValid() && !materials.GetMaterial(id))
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
    if(!CanLoad(source))
    {
        SPARK_LOG_ERROR("Cannot load scene with missing CPU data or invalid resource references.");
        return false;
    }
    if(!UnloadScene())
        return false;
    auto next = std::make_unique<RenderScene>(source);
    if(!UploadMeshes(source.GetMeshStorage(), next->m_meshes))
        return false;
    const auto& textures  = source.GetTextureStorage();
    const auto& materials = source.GetMaterialStorage();
    for(uint32_t i = 0; i < textures.GetTextureCount(); ++i)
    {
        const auto& t = *textures.GetTexture({i});
        if(!next->m_textures.emplace_back(UploadImage(t.width, t.height, t.pixels)))
            return false;
    }
    // Init can run before a frame context is ready for upload. Create global fallback once.
    if(!m_defaultSet && (!next->m_meshes.empty() || materials.GetMaterialCount()))
    {
        constexpr uint8_t white[]{255, 255, 255, 255};
        m_whiteTexture = UploadImage(1, 1, white);
        if(!m_whiteTexture)
            return false;
        m_defaultSet = MakeMaterialSet(*m_whiteTexture);
        if(!m_defaultSet)
            return false;
    }
    for(uint32_t i = 0; i < materials.GetMaterialCount(); ++i)
    {
        const auto& m       = *materials.GetMaterial({i});
        auto        id      = m.baseColorTexture;
        const auto& image   = id.IsValid() ? next->m_textures[id.index] : m_whiteTexture;
        auto&       gpu     = next->m_materials.emplace_back();
        gpu.baseColorFactor = m.baseColorFactor;
        gpu.set             = MakeMaterialSet(*image);
        if(!gpu.set)
            return false;
    }
    m_renderScene = std::move(next);
    return true;
}

rhi::DescriptorSetHandle RenderSystem::MakeMaterialSet(const rhi::Image& image)
{
    auto set = m_device->AllocateDescriptorSet(*m_pipelineLayout->GetDescriptorSetLayout(1));
    if(!set || !set->WriteCombinedImageSampler(0, image.GetView(), *m_sampler, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL))
        return {};
    return set;
}

rhi::ImageHandle RenderSystem::UploadImage(uint32_t width, uint32_t height, std::span<const uint8_t> pixels)
{
    auto staging = m_device->CreateBuffer({pixels.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, rhi::BufferMemoryType::HostVisible});
    if(!staging || !staging->WriteHostData(0, std::as_bytes(pixels)))
        return {};
    auto image = m_device->CreateImage({.format = VK_FORMAT_R8G8B8A8_SRGB,
                                        .extent = {width, height},
                                        .usage  = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT});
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
