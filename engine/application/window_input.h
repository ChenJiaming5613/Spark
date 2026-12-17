#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>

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

    [[nodiscard]] bool IsKeyDown(Key key) const
    {
        const auto index = static_cast<size_t>(key);
        return index < keysDown.size() && keysDown.test(index);
    }
};

}  // namespace spark::application
