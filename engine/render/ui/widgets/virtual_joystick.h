#pragma once

namespace spark::event {
struct JoystickState;
}

namespace spark::ui {
void DrawVirtualJoystick(const event::JoystickState& state);
}
