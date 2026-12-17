#pragma once

#include <vector>
#include "geometry_gpu.h"
#include "rhi/image.h"
#include "rhi/sampler.h"
#include "render_view.h"
#include "rhi/descriptor_set.h"

namespace spark::scene {
class Scene;
class ResourceStorage;
}  // namespace spark::scene

namespace spark::rhi {
class CommandBuffer;
class PipelineLayout;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {

class RenderScene;

// Single-threaded and single-view. The caller owns the frame, render pass and submission.
class RenderSystem
{
public:
    RenderSystem();
    ~RenderSystem();
    RenderSystem(const RenderSystem&)            = delete;
    RenderSystem& operator=(const RenderSystem&) = delete;

    [[nodiscard]] bool Init(rhi::Device& device);

    // Call before recording backbuffer work. An upload submission failure requires frame-loop exit.
    [[nodiscard]] GeometryGpuHandle CreateGeometry(const GeometryCreateInfo& createInfo);

    // Call with a ready command pool before drawing. Unload before destroying the borrowed world.
    [[nodiscard]] bool                LoadScene(scene::Scene& scene);
    [[nodiscard]] bool                UnloadScene();
    [[nodiscard]] const scene::Scene* GetLoadedScene() const;

    // Update the scene first. Keep the renderer and drawn meshes alive until GPU work completes.
    [[nodiscard]] bool Render(rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& renderPassInfo, const RenderView& view);

private:
    bool UploadBatch(std::span<const GeometryCreateInfo> infos, std::vector<GeometryGpuHandle>& batch);

    bool UploadGeometries(const scene::ResourceStorage& storage, std::vector<GeometryGpuHandle>& geometries);
    bool InitForwardResources();
    bool BuildMaterials(RenderScene& target, const scene::ResourceStorage& storage);
    rhi::ImageHandle   UploadImage(uint32_t width, uint32_t height, std::span<const uint8_t> pixels, VkFormat format);
    rhi::ImageHandle   m_whiteTexture, m_flatNormalTexture, m_failedImage;
    rhi::BufferHandle  m_failedMaterialBuffer;
    rhi::SamplerHandle m_sampler;

    struct FrameResources
    {
        rhi::BufferHandle view;
        rhi::BufferHandle lights;
    };

    rhi::Device*                 m_device         = nullptr;
    const rhi::PipelineLayout*   m_pipelineLayout = nullptr;
    std::vector<uint32_t>        m_vertexSpirv, m_fragmentSpirv, m_encodePS;
    std::vector<FrameResources>  m_frames;
    std::unique_ptr<RenderScene> m_renderScene;
    uint64_t                     m_lastFrameId = 0;
    bool                         m_hasRendered = false;
    // Retain buffers referenced by queued or submitted commands until caller teardown.
    rhi::BufferHandle              m_failedStaging;
    std::vector<GeometryGpuHandle> m_failedBatch;
};

}  // namespace spark::render
