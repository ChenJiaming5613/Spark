#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

namespace spark::application {

enum class Key : uint8_t
{
    W,
    A,
    S,
    D,
    Q,
    E,
    LeftShift,
    RightShift,
    Count
};

struct TouchPoint
{
    uint32_t  id            = 0;           // SDL_FingerID
    glm::vec2 position      = {0.F, 0.F};  // window points, origin top-left
    glm::vec2 delta         = {0.F, 0.F};  // movement accumulated this frame, window points
    bool      started       = false;       // finger went down this frame
    bool      startedOverUi = false;       // finger landed over ImGui UI
};

struct WindowInput
{
    std::bitset<static_cast<size_t>(Key::Count)> keysDown;
    bool                                         keyboardFocused      = false;
    bool                                         rightMouseDown       = false;
    bool                                         rightMousePressed    = false;
    bool                                         relativeMouseEnabled = false;
    float                                        mouseDeltaX          = 0.F;
    float                                        mouseDeltaY          = 0.F;
    float                                        wheelDeltaY          = 0.F;
    std::vector<TouchPoint>                      touches;

    [[nodiscard]] bool IsKeyDown(Key key) const
    {
        const auto index = static_cast<size_t>(key);
        return index < keysDown.size() && keysDown.test(index);
    }
};

}  // namespace spark::application
