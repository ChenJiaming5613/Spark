#include "editor/widgets/widget.h"

#include <utility>

namespace spark::editor {

Widget::Widget(std::string title, bool visible)
    : m_title(title.empty() ? "Widget" : std::move(title))
    , m_visible(visible)
{
}

void Widget::SetTitle(std::string title)
{
    m_title = title.empty() ? "Widget" : std::move(title);
}

void Widget::Draw()
{
    if(!m_visible)
        return;

    if(!UsesWindow())
    {
        DrawContent();
        return;
    }

    if(m_windowConfig.defaultSize.x > 0.F && m_windowConfig.defaultSize.y > 0.F)
    {
        ImGui::SetNextWindowSize(ImVec2(m_windowConfig.defaultSize.x, m_windowConfig.defaultSize.y), ImGuiCond_FirstUseEver);
    }
    if(m_windowConfig.defaultPosition.x >= 0.F && m_windowConfig.defaultPosition.y >= 0.F)
    {
        ImGui::SetNextWindowPos(ImVec2(m_windowConfig.defaultPosition.x, m_windowConfig.defaultPosition.y), ImGuiCond_FirstUseEver);
    }

    const ImGuiWindowFlags flags = GetDefaultWindowFlags() | m_windowConfig.flags;
    bool*                  open  = m_windowConfig.closable ? &m_visible : nullptr;
    if(ImGui::Begin(m_title.c_str(), open, flags))
        DrawContent();
    ImGui::End();
}

}  // namespace spark::editor
