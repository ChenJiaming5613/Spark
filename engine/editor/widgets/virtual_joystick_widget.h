#pragma once

#include <optional>
#include <string>

#include "editor/imgui_layer.h"
#include "editor/widgets/widget.h"

namespace spark::input {
class VirtualJoystick;
}

namespace spark::editor {

// Overlay widget that renders a VirtualJoystick without creating an input-capturing window.
// Draws on ImGui's background draw list in non-docking modes, or clipped to the Scene viewport
// on the foreground draw list when a clip rect is set (docking mode). Borrows VirtualJoystick*.
class VirtualJoystickWidget final : public Widget
{
public:
    explicit VirtualJoystickWidget(const input::VirtualJoystick* joystick = nullptr, std::string title = "Virtual Joystick");

    void SetJoystick(const input::VirtualJoystick* joystick) { m_joystick = joystick; }
    [[nodiscard]] const input::VirtualJoystick* GetJoystick() const { return m_joystick; }

    void SetClipRect(std::optional<InputPassthroughRect> rect) { m_clipRect = rect; }
    [[nodiscard]] std::optional<InputPassthroughRect> GetClipRect() const { return m_clipRect; }

    void               DrawContent() override;
    [[nodiscard]] bool UsesWindow() const override { return false; }

private:
    const input::VirtualJoystick*       m_joystick = nullptr;
    std::optional<InputPassthroughRect> m_clipRect;
};

}  // namespace spark::editor
