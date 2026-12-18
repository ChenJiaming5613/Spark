#include "render/ui/imgui_layer.h"

#include <algorithm>
#include <vector>

#include <imgui.h>

#include "rhi/command_buffer.h"
#include "render/passes/imgui_pass.h"
#include "render/ui/imgui_platform.h"

namespace spark::render {

struct ImGuiLayer::Backend
{
    struct Region
    {
        ImVec2 origin;
        ImVec2 size;
    };

    ImGuiPlatform&      platform;
    ImGuiPass           pass;
    std::vector<Region> regions;
    bool                frameOpen = false;

    explicit Backend(ImGuiPlatform& p)
        : platform(p)
    {
    }

    bool Hit(math::vec2 p) const
    {
        return std::any_of(regions.begin(), regions.end(), [p](const Region& region) {
            const auto& [origin, size] = region;
            return p.x >= origin.x && p.y >= origin.y && p.x < origin.x + size.x && p.y < origin.y + size.y;
        });
    }
};

ImGuiLayer::ImGuiLayer() = default;

ImGuiLayer::~ImGuiLayer()
{
    Shutdown();
}

bool ImGuiLayer::Init(rhi::Context& context, rhi::Device& device, ImGuiPlatform& platform, const rhi::RenderPassInfo& pass)
{
    if(m_backend || ImGui::GetCurrentContext())
        return false;

    auto backend = std::make_unique<Backend>(platform);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    if(!backend->platform.Init() || !backend->pass.Init(context, device, pass))
    {
        backend->pass.Shutdown();
        backend->platform.Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    m_backend = std::move(backend);
    // The layer owns this context and reserves its user pointer for panel registration.
    ImGui::GetIO().UserData = m_backend.get();
    m_backend->platform.AttachInput(*this);
    return true;
}

void ImGuiLayer::Shutdown()
{
    if(!m_backend)
        return;
    m_backend->platform.DetachInput();
    CancelFrame();
    ImGui::GetIO().UserData = nullptr;
    m_backend->pass.Shutdown();
    m_backend->platform.Shutdown();
    m_backend.reset();
    ImGui::DestroyContext();
}

void ImGuiLayer::NewFrame()
{
    if(!m_backend)
        return;
    m_backend->regions.clear();
    m_backend->pass.NewFrame();
    m_backend->platform.NewFrame();
    ImGui::NewFrame();
    m_backend->frameOpen = true;
}

void ImGuiLayer::EndFrame()
{
    if(!m_backend || !m_backend->frameOpen)
        return;
    m_backend->frameOpen = false;
    ImGui::Render();
}

void ImGuiLayer::Execute(rhi::CommandBuffer& cmd)
{
    if(!m_backend)
        return;
    auto* data = ImGui::GetDrawData();
    if(data && data->CmdListsCount > 0)
        m_backend->pass.Execute(cmd, *data);
}

void ImGuiLayer::CancelFrame()
{
    if(!m_backend || !m_backend->frameOpen)
        return;
    m_backend->frameOpen = false;
    // Context is still valid here; discard the unfinished frame without drawing.
    ImGui::EndFrame();
}

bool ImGuiLayer::UsesTouch() const
{
    return m_backend && m_backend->platform.UsesTouch();
}

void ImGuiLayer::RegisterCurrentWindow()
{
    auto* backend = static_cast<Backend*>(ImGui::GetIO().UserData);
    if(backend)
        backend->regions.push_back({ImGui::GetWindowPos(), ImGui::GetWindowSize()});
}

bool ImGuiLayer::CaptureKeyboard() const
{
    return m_backend && ImGui::GetIO().WantCaptureKeyboard;
}

bool ImGuiLayer::CaptureMouse() const
{
    return m_backend && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::CaptureMouseAt(math::vec2 position) const
{
    if(!m_backend)
        return false;
    if(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || m_backend->Hit(position))
        return true;
    // When the last cursor position is over a registered panel, its hover
    // flag alone must not capture an earlier press outside that panel.
    const auto cursor = ImGui::GetIO().MousePos;
    return CaptureMouse() && (ImGui::IsAnyItemActive() || !m_backend->Hit({cursor.x, cursor.y}));
}

bool ImGuiLayer::CaptureTouch(uint64_t, math::vec2 position) const
{
    return m_backend && (m_backend->Hit(position) || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup));
}

}  // namespace spark::render
