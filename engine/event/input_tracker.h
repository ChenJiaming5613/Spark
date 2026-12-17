#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <variant>
#include <vector>

#include <glm/glm.hpp>

#include "event_manager.h"
#include "input_events.h"
#include "input_filter.h"
#include "input_state.h"

namespace spark::event {

// Owns the single InputState instance per Application. Device events are
// staged by Process(), filtered once in DispatchCurrentState() against the
// current UI capture, then dispatched and published as one InputStateEvent.
class InputTracker
{
public:
    explicit InputTracker(EventManager& eventManager);

    // Non-owning; nullptr lets all input through. Only change on the main
    // thread and outside input dispatch. Existing ownership is preserved.
    void SetInputFilter(const InputFilter* filter);

    // Once per logical frame: clear edges/deltas, keep held state,
    // suppression flags and continuous touches.
    void BeginFrame();

    void Process(const KeyEvent& event);
    void Process(const MouseButtonEvent& event);
    void Process(const MouseMoveEvent& event);
    void Process(const MouseWheelEvent& event);
    void Process(const TouchDownEvent& event);
    void Process(const TouchMoveEvent& event);
    void Process(const TouchUpEvent& event);
    void Process(const TouchCancelEvent& event);
    void Process(const WindowFocusEvent& event);
    void Process(const WindowResizeEvent& event);
    void Process(const WindowCloseEvent& event);

    void SetRelativeMouseEnabled(bool enabled);

    // Seeds focus/window size directly (not staged) so WSI-init polling cannot
    // drop them in the first BeginFrame.
    void SeedWindowState(bool focused, glm::vec2 windowSize);

    void DispatchCurrentState(float deltaSeconds);

    [[nodiscard]] const InputState& GetState() const;

private:
    enum class MouseOwner : uint8_t
    {
        None,
        UI,
        App,
    };

    struct RealTouch
    {
        uint64_t  id = 0;
        glm::vec2 startPosition{0.F};
        glm::vec2 position{0.F};
        bool      appOwned = false;
    };

    using PendingEvent =
        std::variant<KeyEvent, MouseMoveEvent, MouseButtonEvent, MouseWheelEvent, TouchDownEvent, TouchMoveEvent, TouchUpEvent, TouchCancelEvent, WindowFocusEvent, WindowResizeEvent, WindowCloseEvent>;

    EventManager&      m_eventManager;
    const InputFilter* m_filter = nullptr;
    InputState         m_state;

    std::vector<PendingEvent> m_pending;

    // Physical device state (independent of filtering).
    std::bitset<KeyCount>                    m_realKeysDown{};
    std::bitset<KeyCount>                    m_keySuppressed{};
    std::bitset<MouseButtonCount>            m_realButtonsDown{};
    std::bitset<MouseButtonCount>            m_buttonSuppressed{};
    std::array<MouseOwner, MouseButtonCount> m_buttonOwner{};

    std::vector<RealTouch> m_realTouches;

    glm::vec2 m_realMousePosition{0.F};

    bool m_keyboardCaptured = false;
    bool m_focusLost        = false;
    bool m_ignoreNextDelta  = false;

    [[nodiscard]] bool CaptureKeyboard() const;
    [[nodiscard]] bool CaptureMouse() const;
    [[nodiscard]] bool CaptureTouch(uint64_t id, glm::vec2 position) const;

    [[nodiscard]] MouseOwner CurrentMouseOwner() const;

    void ReconcileCapture();
    void SynthesizeKeyRelease(Key key);
    void SynthesizeButtonRelease(MouseButton button);

    void DispatchOne(const KeyEvent& event);
    void DispatchOne(const MouseMoveEvent& event);
    void DispatchOne(const MouseButtonEvent& event);
    void DispatchOne(const MouseWheelEvent& event);
    void DispatchOne(const TouchDownEvent& event);
    void DispatchOne(const TouchMoveEvent& event);
    void DispatchOne(const TouchUpEvent& event);
    void DispatchOne(const TouchCancelEvent& event);
    void DispatchOne(const WindowFocusEvent& event);
    void DispatchOne(const WindowResizeEvent& event);
    void DispatchOne(const WindowCloseEvent& event);

    [[nodiscard]] RealTouch* FindRealTouch(uint64_t id);
};

}  // namespace spark::event
