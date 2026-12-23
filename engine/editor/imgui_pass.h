#pragma once

#include <cstdint>
#include <vector>

#include "base/hash.h"
#include "render/render_graph/pass.h"
#include "rhi/image.h"

namespace spark::rhi {
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {
class RenderGraphTexture;
}

namespace spark::editor {

enum class ImGuiPassMode : uint8_t
{
    Overlay,    // Draws UI in-place over SceneColor (non-docking).
    Composite,  // Samples offscreen SceneColor and clears/draws UI to backbuffer (docking).
};

// Owns the upstream ImGui Vulkan backend. Consumes the attachment info given
// at Init without retaining it; RenderGraph opens and closes the physical pass.
class ImGuiPass final : public render::IPass
{
public:
    ImGuiPass() = default;
    ~ImGuiPass() override;
    ImGuiPass(const ImGuiPass&)            = delete;
    ImGuiPass& operator=(const ImGuiPass&) = delete;

    [[nodiscard]] bool Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& pass, ImGuiPassMode mode = ImGuiPassMode::Overlay);
    void NewFrame();
    void Setup(render::RenderGraphPass& pass) override;
    bool Execute(render::RenderGraphContext& context) override;
    void Shutdown();

    [[nodiscard]] bool          IsInitialized() const { return m_initialized; }
    [[nodiscard]] ImGuiPassMode GetMode() const { return m_mode; }
    // Valid in Composite mode after Init until Shutdown. Returns 0 otherwise.
    [[nodiscard]] uint64_t GetSceneTextureId(uint32_t frameSlot) const;

private:
    struct SceneSlot
    {
        VkDescriptorSet set       = VK_NULL_HANDLE;
        VkImageView     boundView = VK_NULL_HANDLE;
    };

    std::vector<uint32_t>             m_srgbVertSpirv;
    std::vector<uint32_t>             m_srgbFragSpirv;
    rhi::ImageHandle                  m_placeholderImage;
    std::vector<SceneSlot>            m_sceneSlots;
    const render::RenderGraphTexture* m_sceneInput     = nullptr;
    Hash                              m_renderPassHash = 0;
    ImGuiPassMode                     m_mode           = ImGuiPassMode::Overlay;
    bool                              m_initialized    = false;
};

}  // namespace spark::editor
