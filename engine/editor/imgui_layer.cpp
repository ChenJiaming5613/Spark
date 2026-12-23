#include "editor/imgui_layer.h"

#include <imgui.h>
#include <imgui_internal.h>
#include <string_view>

#include "editor/imgui_platform.h"
#include "rhi/render_pass.h"

namespace spark::editor {
namespace {

bool InPassthroughRect(math::vec2 p, const std::optional<InputPassthroughRect>& rect)
{
    if(!rect)
        return false;
    return p.x >= rect->min.x && p.x <= rect->max.x && p.y >= rect->min.y && p.y <= rect->max.y;
}

bool HitWindow(math::vec2 p, const std::optional<InputPassthroughRect>& passthroughRect)
{
    const ImGuiContext* ctx = ImGui::GetCurrentContext();
    if(!ctx)
        return false;

    const bool inPassthrough = InPassthroughRect(p, passthroughRect) && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    const ImVec2 pos(p.x, p.y);
    const ImVec2 paddingRegular = ctx->Style.TouchExtraPadding;
    const ImVec2 paddingForResize =
        ImMax(paddingRegular, ImVec2(ctx->Style.WindowBorderHoverPadding, ctx->Style.WindowBorderHoverPadding));

    for(const ImGuiWindow* window : ctx->Windows)
    {
        if(!window->Active || window->Hidden || window->IsFallbackWindow || (window->Flags & ImGuiWindowFlags_NoMouseInputs) != 0)
            continue;
        // DockSpace host windows (both outer viewport wrapper and inner DockNodeHost) sit behind docked panels.
        constexpr ImGuiWindowFlags kViewportHostFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoDocking;
        const bool                 isDockHost         = (window->Flags & ImGuiWindowFlags_DockNodeHost) != 0
                                                        || (window->Flags & kViewportHostFlags) == kViewportHostFlags;
        if(isDockHost && (inPassthrough || (window->Flags & ImGuiWindowFlags_NoBackground) != 0))
            continue;
        if(inPassthrough && window->Name && std::string_view(window->Name) == "Scene")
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

bool ImGuiLayer::Init(rhi::Context& context, rhi::Device& device, ImGuiPlatform& platform, const rhi::RenderPassInfo& pass, const ImGuiLayerConfig& config)
{
    if(m_platform || ImGui::GetCurrentContext())
        return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    if(config.enableDocking)
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    if(!platform.Init() || !m_pass.Init(context, device, pass, config.passMode))
    {
        m_pass.Shutdown();
        platform.Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    m_platform       = &platform;
    m_config         = config;
    m_renderPassHash = rhi::RenderPass::CalculateHash(pass);
    m_platform->AttachInput(*this);
    return true;
}

bool ImGuiLayer::EnsureRenderPass(rhi::Context&                context,
                                  rhi::Device&                 device,
                                  const rhi::RenderPassInfo&   pass,
                                  ImGuiPassMode                mode,
                                  const std::function<void()>& onBeforeRecreate)
{
    if(!m_platform)
        return false;

    const Hash hash = rhi::RenderPass::CalculateHash(pass);
    if(hash == m_renderPassHash && mode == m_config.passMode)
        return true;

    ImGuiPlatform*   platform = m_platform;
    ImGuiLayerConfig config   = m_config;
    config.passMode           = mode;
    if(onBeforeRecreate)
        onBeforeRecreate();
    Shutdown();
    return Init(context, device, *platform, pass, config);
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
    m_passthroughRect.reset();
    m_keyboardPassthrough = false;
    m_renderPassHash      = 0;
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

render::IPass& ImGuiLayer::GetPass()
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
    if(!m_platform)
        return false;
    if(ImGui::GetIO().WantTextInput)
        return true;
    const auto cursor = ImGui::GetIO().MousePos;
    if((m_keyboardPassthrough || !HitWindow({cursor.x, cursor.y}, m_passthroughRect)) && !ImGui::IsAnyItemActive()
       && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
        return false;
    return ImGui::GetIO().WantCaptureKeyboard;
}

bool ImGuiLayer::CaptureMouse() const
{
    if(!m_platform)
        return false;
    const auto cursor = ImGui::GetIO().MousePos;
    if(InPassthroughRect({cursor.x, cursor.y}, m_passthroughRect) && !ImGui::IsAnyItemActive()
       && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
        return false;
    return ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::CaptureMouseAt(math::vec2 position) const
{
    if(!m_platform)
        return false;
    if(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) || HitWindow(position, m_passthroughRect))
        return true;
    if(InPassthroughRect(position, m_passthroughRect) && !ImGui::IsAnyItemActive())
        return false;
    // When the last cursor position is over an ImGui window, its hover
    // flag alone must not capture an earlier press outside that window.
    const auto cursor = ImGui::GetIO().MousePos;
    return CaptureMouse() && (ImGui::IsAnyItemActive() || !HitWindow({cursor.x, cursor.y}, m_passthroughRect));
}

bool ImGuiLayer::CaptureTouch(uint64_t, math::vec2 position) const
{
    return m_platform && (HitWindow(position, m_passthroughRect) || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup));
}

}  // namespace spark::editor
