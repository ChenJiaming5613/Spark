#pragma once

namespace spark::input {
struct JoystickState;
}

namespace spark::ui {
void DrawVirtualJoystick(const input::JoystickState& state);
}
