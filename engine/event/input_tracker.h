#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <variant>
#include <vector>

#include "math/math.h"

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
    void SeedWindowState(bool focused, math::vec2 windowSize);

    // Replace stale gestures during repeated zero-extent surface polls.
    void ResetPendingWindowState(bool focused, uint32_t width, uint32_t height);
    void DispatchCurrentState(float deltaSeconds);

    [[nodiscard]] const InputState& GetState() const;

private:
    enum class InputOwner : uint8_t
    {
        None,
        UI,
        App,
        Suppressed,
    };

    using PendingEvent =
        std::variant<KeyEvent, MouseMoveEvent, MouseButtonEvent, MouseWheelEvent, TouchDownEvent, TouchMoveEvent, TouchUpEvent, TouchCancelEvent, WindowFocusEvent, WindowResizeEvent, WindowCloseEvent>;

    EventManager&      m_eventManager;
    const InputFilter* m_filter = nullptr;
    InputState         m_state;

    std::vector<PendingEvent> m_pending;

    // Only replay advances ownership. Later events in the batch cannot affect earlier ones.
    std::array<InputOwner, KeyCount>         m_keyOwner{};
    std::array<InputOwner, MouseButtonCount> m_buttonOwner{};
    std::vector<uint64_t>                    m_uiTouches;
    bool                                     m_focusLost       = false;
    bool                                     m_ignoreNextDelta = false;

    [[nodiscard]] bool CaptureKeyboard() const;
    [[nodiscard]] bool CaptureMouse() const;
    [[nodiscard]] bool CaptureTouch(uint64_t id, math::vec2 position) const;

    [[nodiscard]] InputOwner CurrentMouseOwner() const;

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

    bool RemoveTouch(uint64_t id);
};

}  // namespace spark::event
