#pragma once

#include "mesh.h"
#include "render_view.h"
#include "rhi/descriptor_set.h"

namespace spark::scene {
class Scene;
class MeshStorage;
}  // namespace spark::scene

namespace spark::rhi {
class CommandBuffer;
class PipelineLayout;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {

// Single-threaded and single-view. The caller owns the frame, render pass and submission.
class RenderSystem
{
public:
    RenderSystem() = default;
    ~RenderSystem();
    RenderSystem(const RenderSystem&)            = delete;
    RenderSystem& operator=(const RenderSystem&) = delete;

    [[nodiscard]] bool Init(rhi::Device& device);

    // Call before recording backbuffer work. An upload submission failure requires frame-loop exit.
    [[nodiscard]] MeshHandle CreateMesh(const MeshCreateInfo& createInfo);

    [[nodiscard]] bool PrepareResources(const scene::MeshStorage& storage);

    // Update the scene first. Keep the renderer and drawn meshes alive until GPU work completes.
    [[nodiscard]] bool Render(rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& renderPassInfo, scene::Scene& scene, const RenderView& view);

private:
    bool                      UploadBatch(std::span<const MeshCreateInfo> infos, std::vector<MeshHandle>& batch);
    const scene::MeshStorage* m_sourceStorage = nullptr;
    std::vector<MeshHandle>   m_meshes;
    std::vector<uint32_t>     m_normalVS, m_normalPS;

    struct FrameResources
    {
        rhi::BufferHandle        camera;
        rhi::DescriptorSetHandle set;
    };

    rhi::Device*                m_device         = nullptr;
    const rhi::PipelineLayout*  m_pipelineLayout = nullptr;
    std::vector<uint32_t>       m_vertexSpirv;
    std::vector<uint32_t>       m_fragmentSpirv;
    std::vector<FrameResources> m_frames;
    uint64_t                    m_lastFrameId = 0;
    bool                        m_hasRendered = false;
    // Retain buffers referenced by queued or submitted commands until caller teardown.
    rhi::BufferHandle       m_failedStaging;
    std::vector<MeshHandle> m_failedBatch;
};

}  // namespace spark::render
