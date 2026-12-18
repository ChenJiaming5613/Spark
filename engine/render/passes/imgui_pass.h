#pragma once

struct ImDrawData;

namespace spark::rhi {
class CommandBuffer;
class Context;
class Device;
struct RenderPassInfo;
}  // namespace spark::rhi

namespace spark::render {

// Owns the upstream ImGui Vulkan backend. Consumes the attachment info given
// at Init without retaining it; the caller opens and closes the physical pass.
class ImGuiPass final
{
public:
    ImGuiPass() = default;
    ~ImGuiPass();
    ImGuiPass(const ImGuiPass&)            = delete;
    ImGuiPass& operator=(const ImGuiPass&) = delete;

    [[nodiscard]] bool Init(rhi::Context& context, rhi::Device& device, const rhi::RenderPassInfo& pass);
    void               NewFrame();
    void               Execute(rhi::CommandBuffer& cmd, ImDrawData& data);
    void               Shutdown();

    [[nodiscard]] bool IsInitialized() const { return m_initialized; }

private:
    bool m_initialized = false;
};

}  // namespace spark::render
