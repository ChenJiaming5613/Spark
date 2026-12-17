#pragma once

#include <bitset>
#include <cstdint>
#include <span>
#include <vector>

#include "math/math.h"

#include "input_types.h"

namespace spark::event {

class InputTracker;

// Read-only view of the filtered input for the current frame. The storage is
// owned and updated exclusively by InputTracker; GetState() and InputStateEvent
// both refer to this same instance. Do not retain pointers/spans across the
// next update.
class InputState
{
public:
    [[nodiscard]] bool IsKeyDown(Key key) const;
    [[nodiscard]] bool IsKeyPressed(Key key) const;
    [[nodiscard]] bool IsKeyReleased(Key key) const;

    [[nodiscard]] bool IsMouseButtonDown(MouseButton button) const;
    [[nodiscard]] bool IsMouseButtonPressed(MouseButton button) const;
    [[nodiscard]] bool IsMouseButtonReleased(MouseButton button) const;

    [[nodiscard]] math::vec2                  GetMousePosition() const;
    [[nodiscard]] math::vec2                  GetMouseDelta() const;
    [[nodiscard]] math::vec2                  GetMouseWheelDelta() const;
    [[nodiscard]] std::span<const TouchPoint> GetTouches() const;
    [[nodiscard]] math::vec2                  GetWindowSize() const;
    [[nodiscard]] bool                        IsFocused() const;
    [[nodiscard]] bool                        IsRelativeMouseEnabled() const;

private:
    friend class InputTracker;

    static size_t KeyIndex(Key key);
    static size_t ButtonIndex(MouseButton button);

    std::bitset<KeyCount>         m_keysDown{};
    std::bitset<KeyCount>         m_keysPressed{};
    std::bitset<KeyCount>         m_keysReleased{};
    std::bitset<MouseButtonCount> m_mouseDown{};
    std::bitset<MouseButtonCount> m_mousePressed{};
    std::bitset<MouseButtonCount> m_mouseReleased{};

    math::vec2 m_mousePosition{0.F};
    math::vec2 m_mouseDelta{0.F};
    math::vec2 m_mouseWheelDelta{0.F};
    math::vec2 m_windowSize{0.F};

    std::vector<TouchPoint> m_touches;

    bool m_focused              = false;
    bool m_relativeMouseEnabled = false;
};

}  // namespace spark::event
