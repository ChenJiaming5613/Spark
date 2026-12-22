#pragma once

#include <string>

#include "editor/widgets/widget.h"

namespace spark::input {
class VirtualJoystick;
}

namespace spark::editor {

// Overlay widget that renders a VirtualJoystick onto ImGui's background draw list
// without creating an input-capturing window. Borrows VirtualJoystick*.
class VirtualJoystickWidget final : public Widget
{
public:
    explicit VirtualJoystickWidget(const input::VirtualJoystick* joystick = nullptr, std::string title = "Virtual Joystick");

    void SetJoystick(const input::VirtualJoystick* joystick) { m_joystick = joystick; }
    [[nodiscard]] const input::VirtualJoystick* GetJoystick() const { return m_joystick; }

    void               DrawContent() override;
    [[nodiscard]] bool UsesWindow() const override { return false; }

private:
    const input::VirtualJoystick* m_joystick = nullptr;
};

}  // namespace spark::editor
