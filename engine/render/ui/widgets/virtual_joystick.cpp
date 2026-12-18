#include "virtual_joystick.h"

#include <algorithm>
#include <imgui.h>
#include "event/virtual_joystick.h"

namespace spark::ui {
void DrawVirtualJoystick(const event::JoystickState& stick)
{
    ImDrawList*  draw = ImGui::GetBackgroundDrawList();
    const ImVec2 center(stick.center.x, stick.center.y);
    const float  thickness = std::max(2.F, stick.radius * 0.04F);
    if(!stick.active)
    {
        draw->AddCircle(center, stick.radius, IM_COL32(255, 255, 255, 60), 48, thickness);
        draw->AddCircleFilled(center, stick.radius * 0.35F, IM_COL32(255, 255, 255, 40), 32);
    }
    else
    {
        draw->AddCircleFilled(center, stick.radius, IM_COL32(0, 0, 0, 50), 48);
        draw->AddCircle(center, stick.radius, IM_COL32(255, 255, 255, 150), 48, thickness);
        draw->AddCircleFilled(ImVec2(stick.knob.x, stick.knob.y), stick.radius * 0.35F, IM_COL32(255, 255, 255, 140), 32);
    }
}

}  // namespace spark::ui
