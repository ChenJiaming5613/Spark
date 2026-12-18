#include "input_state.h"

namespace spark::input {

size_t InputState::KeyIndex(Key key)
{
    return static_cast<size_t>(key);
}

size_t InputState::ButtonIndex(MouseButton button)
{
    return static_cast<size_t>(button);
}

bool InputState::IsKeyDown(Key key) const
{
    return m_keysDown.test(KeyIndex(key));
}

bool InputState::IsKeyPressed(Key key) const
{
    return m_keysPressed.test(KeyIndex(key));
}

bool InputState::IsKeyReleased(Key key) const
{
    return m_keysReleased.test(KeyIndex(key));
}

bool InputState::IsMouseButtonDown(MouseButton button) const
{
    return m_mouseDown.test(ButtonIndex(button));
}

bool InputState::IsMouseButtonPressed(MouseButton button) const
{
    return m_mousePressed.test(ButtonIndex(button));
}

bool InputState::IsMouseButtonReleased(MouseButton button) const
{
    return m_mouseReleased.test(ButtonIndex(button));
}

math::vec2 InputState::GetMousePosition() const
{
    return m_mousePosition;
}

math::vec2 InputState::GetMouseDelta() const
{
    return m_mouseDelta;
}

math::vec2 InputState::GetMouseWheelDelta() const
{
    return m_mouseWheelDelta;
}

std::span<const TouchPoint> InputState::GetTouches() const
{
    return m_touches;
}

math::vec2 InputState::GetWindowSize() const
{
    return m_windowSize;
}

bool InputState::IsFocused() const
{
    return m_focused;
}

bool InputState::IsRelativeMouseEnabled() const
{
    return m_relativeMouseEnabled;
}

}  // namespace spark::input
