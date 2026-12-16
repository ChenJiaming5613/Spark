#pragma once

#include "mesh.h"
#include "render_view.h"
#include "rhi/descriptor_set.h"

namespace spark::scene {
class Scene;
}

namespace spark::rhi {
class CommandBuffer;
class PipelineLayout;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {

// Single-threaded and single-view. The caller owns the frame, render pass and submission.
class Renderer
{
public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&)            = delete;
    Renderer& operator=(const Renderer&) = delete;

    [[nodiscard]] bool Init(rhi::Device& device);

    // Call before recording backbuffer work. An upload submission failure requires frame-loop exit.
    [[nodiscard]] MeshHandle CreateMesh(const MeshCreateInfo& createInfo);

    // Update the scene first. Keep the renderer and drawn meshes alive until GPU work completes.
    [[nodiscard]] bool Render(rhi::CommandBuffer& cmd, const rhi::RenderPassInfo& renderPassInfo, scene::Scene& scene, const RenderView& view);

private:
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
    rhi::BufferHandle m_failedStaging;
    MeshHandle        m_failedMesh;
};

}  // namespace spark::render
