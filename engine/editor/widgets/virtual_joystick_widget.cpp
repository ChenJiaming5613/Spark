#include "editor/widgets/virtual_joystick_widget.h"

#include <algorithm>
#include <imgui.h>
#include <utility>

#include "input/virtual_joystick.h"

namespace spark::editor {

VirtualJoystickWidget::VirtualJoystickWidget(const input::VirtualJoystick* joystick, std::string title)
    : Widget(std::move(title))
    , m_joystick(joystick)
{
}

void VirtualJoystickWidget::DrawContent()
{
    if(!m_joystick)
        return;

    const auto& stick = m_joystick->GetState();
    if(stick.radius <= 0.F)
        return;

    ImDrawList* draw = m_clipRect ? ImGui::GetForegroundDrawList() : ImGui::GetBackgroundDrawList();
    if(m_clipRect)
        draw->PushClipRect(ImVec2(m_clipRect->min.x, m_clipRect->min.y), ImVec2(m_clipRect->max.x, m_clipRect->max.y), true);

    const ImVec2 center(stick.center.x, stick.center.y);
    const float  thickness = std::max(1.5F, stick.radius * 0.04F);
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

    if(m_clipRect)
        draw->PopClipRect();
}

}  // namespace spark::editor
