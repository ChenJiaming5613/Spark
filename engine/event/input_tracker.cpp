#include "input_tracker.h"

#include <algorithm>

namespace spark::event {

InputTracker::InputTracker(EventManager& eventManager)
    : m_eventManager(eventManager)
{
    m_buttonOwner.fill(MouseOwner::None);
}

void InputTracker::SetInputFilter(const InputFilter* filter)
{
    m_filter = filter;
}

void InputTracker::BeginFrame()
{
    m_state.m_keysPressed.reset();
    m_state.m_keysReleased.reset();
    m_state.m_mousePressed.reset();
    m_state.m_mouseReleased.reset();
    m_state.m_mouseDelta      = glm::vec2{0.F};
    m_state.m_mouseWheelDelta = glm::vec2{0.F};

    for(TouchPoint& touch : m_state.m_touches)
    {
        touch.delta = glm::vec2{0.F};
    }

    m_pending.clear();
}

bool InputTracker::CaptureKeyboard() const
{
    return m_filter && m_filter->CaptureKeyboard();
}

bool InputTracker::CaptureMouse() const
{
    return m_filter && m_filter->CaptureMouse();
}

bool InputTracker::CaptureTouch(uint64_t id, glm::vec2 position) const
{
    return m_filter && m_filter->CaptureTouch(id, position);
}

InputTracker::MouseOwner InputTracker::CurrentMouseOwner() const
{
    for(size_t i = 0; i < MouseButtonCount; ++i)
    {
        if(m_realButtonsDown.test(i) && m_buttonOwner[i] == MouseOwner::App)
        {
            return MouseOwner::App;
        }
    }
    for(size_t i = 0; i < MouseButtonCount; ++i)
    {
        if(m_realButtonsDown.test(i) && m_buttonOwner[i] == MouseOwner::UI)
        {
            return MouseOwner::UI;
        }
    }
    return CaptureMouse() ? MouseOwner::UI : MouseOwner::App;
}

void InputTracker::Process(const KeyEvent& event)
{
    const size_t index = InputState::KeyIndex(event.key);
    if(index < KeyCount)
    {
        if(event.action == KeyAction::Released)
        {
            m_realKeysDown.reset(index);
        }
        else
        {
            m_realKeysDown.set(index);
        }
    }
    m_pending.emplace_back(event);
}

void InputTracker::Process(const MouseButtonEvent& event)
{
    const size_t index = InputState::ButtonIndex(event.button);
    if(index < MouseButtonCount)
    {
        if(event.pressed)
        {
            m_realButtonsDown.set(index);
        }
        else
        {
            m_realButtonsDown.reset(index);
        }
    }
    m_pending.emplace_back(event);
}

void InputTracker::Process(const MouseMoveEvent& event)
{
    m_realMousePosition = event.position;
    m_pending.emplace_back(event);
}

void InputTracker::Process(const MouseWheelEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const TouchDownEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const TouchMoveEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const TouchUpEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const TouchCancelEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const WindowFocusEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const WindowResizeEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const WindowCloseEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::SetRelativeMouseEnabled(bool enabled)
{
    m_state.m_relativeMouseEnabled = enabled;
    if(enabled)
    {
        m_ignoreNextDelta = true;
    }
}

void InputTracker::SeedWindowState(bool focused, glm::vec2 windowSize)
{
    m_state.m_focused    = focused;
    m_state.m_windowSize = windowSize;
    m_focusLost          = !focused;
}

const InputState& InputTracker::GetState() const
{
    return m_state;
}

void InputTracker::SynthesizeKeyRelease(Key key)
{
    const size_t index = InputState::KeyIndex(key);
    if(!m_state.m_keysDown.test(index))
    {
        return;
    }
    m_state.m_keysDown.reset(index);
    m_state.m_keysReleased.set(index);
    m_eventManager.Dispatch(KeyEvent{key, KeyAction::Released});
}

void InputTracker::SynthesizeButtonRelease(MouseButton button)
{
    const size_t index = InputState::ButtonIndex(button);
    if(!m_state.m_mouseDown.test(index))
    {
        return;
    }
    m_state.m_mouseDown.reset(index);
    m_state.m_mouseReleased.set(index);
    m_eventManager.Dispatch(MouseButtonEvent{button, false, m_realMousePosition});
}

void InputTracker::ReconcileCapture()
{
    const bool wantKeyboard = CaptureKeyboard();
    if(wantKeyboard && !m_keyboardCaptured)
    {
        // UI just took the keyboard: every key currently held by the business
        // layer gets one synthetic release, then stays suppressed until its
        // real release and a fresh press.
        for(size_t i = 0; i < KeyCount; ++i)
        {
            if(m_state.m_keysDown.test(i))
            {
                SynthesizeKeyRelease(static_cast<Key>(i));
                m_keySuppressed.set(i);
            }
        }
    }
    m_keyboardCaptured = wantKeyboard;
}

InputTracker::RealTouch* InputTracker::FindRealTouch(uint64_t id)
{
    auto it =
        std::find_if(m_realTouches.begin(), m_realTouches.end(), [id](const RealTouch& touch) { return touch.id == id; });
    return it == m_realTouches.end() ? nullptr : &*it;
}

void InputTracker::DispatchOne(const KeyEvent& event)
{
    if(m_focusLost)
    {
        return;
    }

    const size_t index = InputState::KeyIndex(event.key);
    if(index >= KeyCount)
    {
        return;
    }

    if(CaptureKeyboard())
    {
        return;
    }

    if(m_keySuppressed.test(index))
    {
        if(event.action == KeyAction::Released)
        {
            m_keySuppressed.reset(index);
        }
        return;
    }

    switch(event.action)
    {
        case KeyAction::Pressed:
            m_state.m_keysDown.set(index);
            m_state.m_keysPressed.set(index);
            m_eventManager.Dispatch(event);
            break;
        case KeyAction::Repeated:
            if(m_state.m_keysDown.test(index))
            {
                m_eventManager.Dispatch(event);
            }
            break;
        case KeyAction::Released:
            if(m_state.m_keysDown.test(index))
            {
                m_state.m_keysDown.reset(index);
                m_state.m_keysReleased.set(index);
                m_eventManager.Dispatch(event);
            }
            break;
    }
}

void InputTracker::DispatchOne(const MouseMoveEvent& event)
{
    if(m_focusLost)
    {
        return;
    }

    if(CurrentMouseOwner() == MouseOwner::UI)
    {
        return;
    }

    if(m_ignoreNextDelta && m_state.m_relativeMouseEnabled)
    {
        m_ignoreNextDelta       = false;
        m_state.m_mousePosition = event.position;
        return;
    }
    m_ignoreNextDelta = false;

    m_state.m_mousePosition = event.position;
    m_state.m_mouseDelta += event.delta;
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const MouseButtonEvent& event)
{
    if(m_focusLost)
    {
        return;
    }

    const size_t index = InputState::ButtonIndex(event.button);
    if(index >= MouseButtonCount)
    {
        return;
    }

    if(event.pressed)
    {
        // Ownership is decided once, at press time, and survives moving across
        // panels for the whole drag.
        const MouseOwner owner = CaptureMouse() ? MouseOwner::UI : MouseOwner::App;
        m_buttonOwner[index]   = owner;
        if(owner == MouseOwner::App)
        {
            m_state.m_mouseDown.set(index);
            m_state.m_mousePressed.set(index);
            m_eventManager.Dispatch(event);
        }
        return;
    }

    const MouseOwner owner = m_buttonOwner[index];
    m_buttonOwner[index]   = MouseOwner::None;

    if(m_buttonSuppressed.test(index))
    {
        m_buttonSuppressed.reset(index);
        return;
    }

    if(owner == MouseOwner::App && m_state.m_mouseDown.test(index))
    {
        m_state.m_mouseDown.reset(index);
        m_state.m_mouseReleased.set(index);
        m_eventManager.Dispatch(event);
    }
}

void InputTracker::DispatchOne(const MouseWheelEvent& event)
{
    if(m_focusLost || CurrentMouseOwner() == MouseOwner::UI)
    {
        return;
    }
    m_state.m_mouseWheelDelta += event.delta;
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const TouchDownEvent& event)
{
    if(m_focusLost)
    {
        return;
    }

    if(FindRealTouch(event.id))
    {
        return;
    }

    const bool appOwned = !CaptureTouch(event.id, event.position);
    m_realTouches.push_back(RealTouch{event.id, event.position, event.position, appOwned});

    if(appOwned)
    {
        m_state.m_touches.push_back(TouchPoint{event.id, event.position, event.position, glm::vec2{0.F}, true});
        m_eventManager.Dispatch(event);
    }
}

void InputTracker::DispatchOne(const TouchMoveEvent& event)
{
    if(m_focusLost)
    {
        return;
    }

    RealTouch* real = FindRealTouch(event.id);
    if(!real || !real->appOwned)
    {
        return;
    }
    real->position = event.position;

    auto it = std::find_if(m_state.m_touches.begin(), m_state.m_touches.end(),
                           [id = event.id](const TouchPoint& touch) { return touch.id == id; });
    if(it == m_state.m_touches.end())
    {
        return;
    }
    it->position = event.position;
    it->delta += event.delta;
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const TouchUpEvent& event)
{
    RealTouch* real     = FindRealTouch(event.id);
    const bool appOwned = real && real->appOwned;
    if(real)
    {
        m_realTouches.erase(std::remove_if(m_realTouches.begin(), m_realTouches.end(),
                                           [id = event.id](const RealTouch& touch) { return touch.id == id; }),
                            m_realTouches.end());
    }

    if(!appOwned)
    {
        return;
    }

    auto it = std::find_if(m_state.m_touches.begin(), m_state.m_touches.end(),
                           [id = event.id](const TouchPoint& touch) { return touch.id == id; });
    if(it != m_state.m_touches.end())
    {
        m_state.m_touches.erase(it);
    }
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const TouchCancelEvent& event)
{
    RealTouch* real     = FindRealTouch(event.id);
    const bool appOwned = real && real->appOwned;
    if(real)
    {
        m_realTouches.erase(std::remove_if(m_realTouches.begin(), m_realTouches.end(),
                                           [id = event.id](const RealTouch& touch) { return touch.id == id; }),
                            m_realTouches.end());
    }

    if(!appOwned)
    {
        return;
    }

    auto it = std::find_if(m_state.m_touches.begin(), m_state.m_touches.end(),
                           [id = event.id](const TouchPoint& touch) { return touch.id == id; });
    if(it != m_state.m_touches.end())
    {
        m_state.m_touches.erase(it);
    }
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const WindowFocusEvent& event)
{
    if(!event.focused && !m_focusLost)
    {
        // Lost focus: release everything the business layer still holds,
        // cancel touches, and clear accumulated state. Real mouse lock is
        // released by the platform when it observes the same focus change.
        for(size_t i = 0; i < KeyCount; ++i)
        {
            if(m_state.m_keysDown.test(i))
            {
                SynthesizeKeyRelease(static_cast<Key>(i));
            }
            m_keySuppressed.set(i);
        }
        for(size_t i = 0; i < MouseButtonCount; ++i)
        {
            if(m_state.m_mouseDown.test(i))
            {
                SynthesizeButtonRelease(static_cast<MouseButton>(i));
            }
            else
            {
                m_buttonSuppressed.set(i);
            }
            m_buttonOwner[i] = MouseOwner::None;
        }
        for(const TouchPoint& touch : m_state.m_touches)
        {
            m_eventManager.Dispatch(TouchCancelEvent{touch.id});
        }
        m_state.m_touches.clear();
        m_realTouches.clear();
        m_state.m_mouseDelta           = glm::vec2{0.F};
        m_state.m_mouseWheelDelta      = glm::vec2{0.F};
        m_state.m_relativeMouseEnabled = false;
        m_focusLost                    = true;
    }
    else if(event.focused)
    {
        m_focusLost = false;
    }
    m_state.m_focused = event.focused;
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const WindowResizeEvent& event)
{
    m_state.m_windowSize = glm::vec2{static_cast<float>(event.width), static_cast<float>(event.height)};
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const WindowCloseEvent& event)
{
    if(!m_focusLost)
    {
        DispatchOne(WindowFocusEvent{false});
    }
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchCurrentState(float deltaSeconds)
{
    ReconcileCapture();

    for(const PendingEvent& pending : m_pending)
    {
        std::visit([this](const auto& event) { DispatchOne(event); }, pending);
    }

    m_eventManager.Dispatch(InputStateEvent{m_state, deltaSeconds});
}

}  // namespace spark::event
