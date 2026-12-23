#include "editor/widgets/scene_viewport_widget.h"

#include <algorithm>
#include <imgui.h>

namespace spark::editor {

SceneViewportWidget::SceneViewportWidget()
    : Widget("Scene", true)
{
}

void SceneViewportWidget::SetSceneTexture(uint64_t textureId, VkExtent2D sceneExtent)
{
    m_textureId = textureId;
    if(sceneExtent.width != m_sceneExtent.width || sceneExtent.height != m_sceneExtent.height)
    {
        m_sceneExtent = sceneExtent;
        m_editWidth   = static_cast<int>(sceneExtent.width);
        m_editHeight  = static_cast<int>(sceneExtent.height);
    }
}

std::optional<VkExtent2D> SceneViewportWidget::ConsumeRequestedExtent()
{
    auto requested = m_requestedExtent;
    m_requestedExtent.reset();
    return requested;
}

ImGuiWindowFlags SceneViewportWidget::GetDefaultWindowFlags() const
{
    return ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
}

void SceneViewportWidget::DrawContent()
{
    m_imageRect.reset();
    m_focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_None);

    // Top resolution bar: edit width/height and commit on Enter or Apply.
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Resolution");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(72.F);
    const bool commitW = ImGui::InputInt("##SceneWidth", &m_editWidth, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    ImGui::TextUnformatted("x");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(72.F);
    const bool commitH = ImGui::InputInt("##SceneHeight", &m_editHeight, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const bool apply = ImGui::Button("Apply");

    if(commitW || commitH || apply)
    {
        const auto clampedW =
            static_cast<uint32_t>(std::clamp(m_editWidth, static_cast<int>(kMinResolution), static_cast<int>(kMaxResolution)));
        const auto clampedH =
            static_cast<uint32_t>(std::clamp(m_editHeight, static_cast<int>(kMinResolution), static_cast<int>(kMaxResolution)));
        m_editWidth  = static_cast<int>(clampedW);
        m_editHeight = static_cast<int>(clampedH);
        if(clampedW != m_sceneExtent.width || clampedH != m_sceneExtent.height)
            m_requestedExtent = VkExtent2D{clampedW, clampedH};
    }

    ImGui::Separator();

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if(m_textureId == 0 || avail.x <= 0.F || avail.y <= 0.F || m_sceneExtent.width == 0U || m_sceneExtent.height == 0U)
        return;

    const float  sceneW = static_cast<float>(m_sceneExtent.width);
    const float  sceneH = static_cast<float>(m_sceneExtent.height);
    const float  scale  = std::min(avail.x / sceneW, avail.y / sceneH);
    const ImVec2 drawSize(sceneW * scale, sceneH * scale);
    const ImVec2 offset((avail.x - drawSize.x) * 0.5F, (avail.y - drawSize.y) * 0.5F);

    const ImVec2 cursorPos = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(cursorPos.x + offset.x, cursorPos.y + offset.y));
    const ImVec2 imageMin = ImGui::GetCursorScreenPos();
    ImGui::Image(static_cast<ImTextureID>(m_textureId), drawSize);

    m_imageRect = InputPassthroughRect{
        .min = {imageMin.x, imageMin.y},
        .max = {imageMin.x + drawSize.x, imageMin.y + drawSize.y},
    };
}

}  // namespace spark::editor
