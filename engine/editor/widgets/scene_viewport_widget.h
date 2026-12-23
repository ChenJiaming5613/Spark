#pragma once

#include <cstdint>
#include <optional>

#include "editor/imgui_layer.h"
#include "editor/widgets/widget.h"

namespace spark::editor {

// Displays the offscreen rendered scene texture aspect-fitted inside a dockable panel,
// with a top bar to adjust the logical scene rendering resolution.
class SceneViewportWidget final : public Widget
{
public:
    static constexpr VkExtent2D kDefaultSceneExtent{1280U, 720U};
    static constexpr uint32_t   kMinResolution = 64U;
    static constexpr uint32_t   kMaxResolution = 4096U;

    SceneViewportWidget();

    // Updates the displayed texture and current logical scene extent for the frame (non-owning).
    void SetSceneTexture(uint64_t textureId, VkExtent2D sceneExtent);

    // Consumes a user-confirmed resolution change from the top bar input fields.
    [[nodiscard]] std::optional<VkExtent2D> ConsumeRequestedExtent();

    // Screen-space rectangle of the actual rendered image (excluding letterbox bars and top bar).
    // Empty when the viewport is hidden, collapsed, or has no valid image.
    [[nodiscard]] std::optional<InputPassthroughRect> GetImageRect() const { return m_imageRect; }
    [[nodiscard]] bool                                IsFocused() const { return m_focused; }

    void ResetFrameState()
    {
        m_imageRect.reset();
        m_focused = false;
    }
    void DrawContent() override;

protected:
    [[nodiscard]] ImGuiWindowFlags GetDefaultWindowFlags() const override;

private:
    uint64_t                            m_textureId   = 0;
    VkExtent2D                          m_sceneExtent = kDefaultSceneExtent;
    int                                 m_editWidth   = static_cast<int>(kDefaultSceneExtent.width);
    int                                 m_editHeight  = static_cast<int>(kDefaultSceneExtent.height);
    std::optional<VkExtent2D>           m_requestedExtent;
    std::optional<InputPassthroughRect> m_imageRect;
    bool                                m_focused = false;
};

}  // namespace spark::editor
