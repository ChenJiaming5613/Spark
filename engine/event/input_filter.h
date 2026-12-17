#pragma once

#include <cstdint>

#include <glm/glm.hpp>

namespace spark::event {

// Non-owning capture query installed into InputTracker by the UI layer.
class InputFilter
{
public:
    virtual ~InputFilter() = default;

    [[nodiscard]] virtual bool CaptureKeyboard() const = 0;
    [[nodiscard]] virtual bool CaptureMouse() const    = 0;
    [[nodiscard]] virtual bool CaptureMouseAt(glm::vec2) const { return CaptureMouse(); }
    [[nodiscard]] virtual bool CaptureTouch(uint64_t id, glm::vec2 position) const = 0;
};

}  // namespace spark::event
