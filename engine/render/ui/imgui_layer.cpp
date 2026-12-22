#include "render/ui/imgui_layer.h"

#include <imgui.h>
#include <imgui_internal.h>

#include "render/ui/imgui_platform.h"

namespace spark::render {
namespace {

bool HitWindow(math::vec2 p)
{
    const ImGuiContext* ctx = ImGui::GetCurrentContext();
    if(!ctx)
        return false;

    const ImVec2 pos(p.x, p.y);
    const ImVec2 paddingRegular = ctx->Style.TouchExtraPadding;
    const ImVec2 paddingForResize =
        ImMax(paddingRegular, ImVec2(ctx->Style.WindowBorderHoverPadding, ctx->Style.WindowBorderHoverPadding));

    for(const ImGuiWindow* window : ctx->Windows)
    {
        if(!window->Active || window->Hidden || (window->Flags & ImGuiWindowFlags_NoMouseInputs) != 0)
            continue;

        const ImVec2 padding = (window->Flags & (ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) != 0 ?
                                   paddingRegular :
                                   paddingForResize;
        if(!window->OuterRectClipped.ContainsWithPad(pos, padding))
            continue;

        if(window->HitTestHoleSize.x != 0)
        {
            const ImVec2 holeMin(window->Pos.x + static_cast<float>(window->HitTestHoleOffset.x),
                                 window->Pos.y + static_cast<float>(window->HitTestHoleOffset.y));
            const ImVec2 holeMax(holeMin.x + static_cast<float>(window->HitTestHoleSize.x),
                                 holeMin.y + static_cast<float>(window->HitTestHoleSize.y));
            if(ImRect(holeMin, holeMax).Contains(pos))
                continue;
        }
        return true;
    }
    return false;
}

}  // namespace

ImGuiLayer::~ImGuiLayer()
{
    Shutdown();
}

bool ImGuiLayer::Init(rhi::Context& context, rhi::Device& device, ImGuiPlatform& platform, const rhi::RenderPassInfo& pass)
{
    if(m_platform || ImGui::GetCurrentContext())
        return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    if(!platform.Init() || !m_pass.Init(context, device, pass))
    {
        m_pass.Shutdown();
        platform.Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    m_platform = &platform;
    m_platform->AttachInput(*this);
    return true;
}

void ImGuiLayer::Shutdown()
{
    if(!m_platform)
        return;
    m_platform->DetachInput();
    CancelFrame();
    m_pass.Shutdown();
    m_platform->Shutdown();
    m_platform = nullptr;
    ImGui::DestroyContext();
}

void ImGuiLayer::NewFrame()
{
    if(!m_platform)
        return;
    m_pass.NewFrame();
    m_platform->NewFrame();
    ImGui::NewFrame();
    m_frameOpen = true;
}

void ImGuiLayer::EndFrame()
{
    if(!m_platform || !m_frameOpen)
        return;
    m_frameOpen = false;
    ImGui::Render();
}

IPass& ImGuiLayer::GetPass()
{
    return m_pass;
}

void ImGuiLayer::CancelFrame()
{
    if(!m_platform || !m_frameOpen)
        return;
    m_frameOpen = false;
    // Context is still valid here; discard the unfinished frame without drawing.
    ImGui::EndFrame();
}

bool ImGuiLayer::CaptureKeyboard() const
{
    return m_platform && ImGui::GetIO().WantCaptureKeyboard;
}

bool ImGuiLayer::CaptureMouse() const
{
    return m_platform && ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::CaptureMouseAt(math::vec2 position) const
{
    if(!m_platform)
        return false;
    if(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || HitWindow(position))
        return true;
    // When the last cursor position is over an ImGui window, its hover
    // flag alone must not capture an earlier press outside that window.
    const auto cursor = ImGui::GetIO().MousePos;
    return CaptureMouse() && (ImGui::IsAnyItemActive() || !HitWindow({cursor.x, cursor.y}));
}

bool ImGuiLayer::CaptureTouch(uint64_t, math::vec2 position) const
{
    return m_platform && (HitWindow(position) || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup));
}

}  // namespace spark::render
