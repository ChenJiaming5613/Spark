#pragma once

#include <memory>
#include <vector>
#include "geometry_gpu.h"
#include "render_graph/render_graph.h"
#include "passes/forward_lit_pass.h"
#include "rhi/image.h"
#include "rhi/sampler.h"
#include "render_view.h"
#include "rhi/descriptor_set.h"
#include "base/hash.h"

namespace spark::scene {
class Scene;
class ResourceStorage;
struct TextureData;
}  // namespace spark::scene

namespace spark::rhi {
class CommandBuffer;
class Context;
class Device;
class PipelineLayout;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {

class ImGuiLayer;
class ImGuiPlatform;
class RenderScene;

struct RenderSystemCreateInfo
{
    rhi::Device*   device        = nullptr;
    rhi::Context*  context       = nullptr;
    ImGuiPlatform* imguiPlatform = nullptr;
};

// Single-threaded and single-view. The caller owns the frame. The graph records and enqueues rendering.
class RenderSystem
{
public:
    RenderSystem();
    ~RenderSystem();
    RenderSystem(const RenderSystem&)            = delete;
    RenderSystem& operator=(const RenderSystem&) = delete;

    [[nodiscard]] bool Init(rhi::Device& device);
    [[nodiscard]] bool Init(const RenderSystemCreateInfo& info);

    [[nodiscard]] bool HasImGui() const { return m_imguiLayer != nullptr; }

    // Call from PrepareFrame to open the UI frame. No-op when UI is disabled.
    [[nodiscard]] bool BeginFrame();

    // Call before recording backbuffer work. An upload submission failure requires frame-loop exit.
    [[nodiscard]] GeometryGpuHandle CreateGeometry(const GeometryCreateInfo& createInfo);

    // Call with a ready command pool before drawing. Unload before destroying the borrowed world.
    [[nodiscard]] bool                LoadScene(scene::Scene& scene);
    [[nodiscard]] bool                UnloadScene();
    [[nodiscard]] const scene::Scene* GetLoadedScene() const;

    // Update the scene first. Keep the renderer and drawn meshes alive until GPU work completes.
    [[nodiscard]] bool Render(const RenderView& view);

private:
    bool UploadBatch(std::span<const GeometryCreateInfo> infos, std::vector<GeometryGpuHandle>& batch);

    bool UploadGeometries(const scene::ResourceStorage& storage, std::vector<GeometryGpuHandle>& geometries);
    bool InitForwardResources();
    bool BuildMaterials(RenderScene& target, const scene::ResourceStorage& storage);
    friend class ForwardLitPass;
    bool                PrepareGraph(const rhi::RenderPassInfo& pass);
    ForwardLitPass      m_forwardLitPass{*this};
    RenderGraph         m_renderGraph;
    BackbufferInfo      m_output{};
    VkFormat            m_depthFormat = VK_FORMAT_UNDEFINED;
    RenderView          m_view{};
    rhi::Context*       m_context = nullptr;
    void                AbandonImGuiFrame();
    rhi::ImageHandle    UploadImage(const scene::TextureData& texture, bool generateMipmaps);
    rhi::ImageHandle    m_whiteTexture, m_flatNormalTexture, m_failedImage;
    rhi::BufferHandle   m_failedMaterialBuffer;
    rhi::BufferHandle   m_dummyVertexBuffer;
    const rhi::Sampler* m_defaultSampler = nullptr;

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

    std::unique_ptr<ImGuiLayer> m_imguiLayer;
    ImGuiPlatform*              m_imguiPlatform  = nullptr;
    Hash                        m_imguiPassHash  = 0;
    uint64_t                    m_imguiFrameId   = 0;
    bool                        m_imguiFrameOpen = false;
    bool                        m_imguiEnabled   = false;

    // Retain buffers referenced by queued or submitted commands until caller teardown.
    rhi::BufferHandle              m_failedStaging;
    std::vector<GeometryGpuHandle> m_failedBatch;
};

}  // namespace spark::render
