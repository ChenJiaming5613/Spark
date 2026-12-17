#include "input_tracker.h"

#include <algorithm>

namespace spark::event {

InputTracker::InputTracker(EventManager& eventManager)
    : m_eventManager(eventManager)
{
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
    m_state.m_mouseDelta      = math::vec2{0.F};
    m_state.m_mouseWheelDelta = math::vec2{0.F};

    for(TouchPoint& touch : m_state.m_touches)
    {
        touch.pressed = false;
        touch.delta   = math::vec2{0.F};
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

bool InputTracker::CaptureTouch(uint64_t id, math::vec2 position) const
{
    return m_filter && m_filter->CaptureTouch(id, position);
}

InputTracker::InputOwner InputTracker::CurrentMouseOwner() const
{
    if(std::find(m_buttonOwner.begin(), m_buttonOwner.end(), InputOwner::App) != m_buttonOwner.end())
        return InputOwner::App;
    if(std::find(m_buttonOwner.begin(), m_buttonOwner.end(), InputOwner::UI) != m_buttonOwner.end())
        return InputOwner::UI;
    return CaptureMouse() ? InputOwner::UI : InputOwner::App;
}

void InputTracker::Process(const KeyEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const MouseButtonEvent& event)
{
    m_pending.emplace_back(event);
}

void InputTracker::Process(const MouseMoveEvent& event)
{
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

void InputTracker::SeedWindowState(bool focused, math::vec2 windowSize)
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
    m_eventManager.Dispatch(MouseButtonEvent{button, false, m_state.m_mousePosition});
}

void InputTracker::ReconcileCapture()
{
    if(!CaptureKeyboard())
        return;
    for(size_t i = 0; i < KeyCount; ++i)
    {
        if(m_keyOwner[i] == InputOwner::App)
        {
            m_keyOwner[i] = InputOwner::Suppressed;
            SynthesizeKeyRelease(static_cast<Key>(i));
        }
    }
}

void InputTracker::DispatchOne(const KeyEvent& event)
{
    const size_t index = InputState::KeyIndex(event.key);
    if(m_focusLost || index >= KeyCount)
        return;

    auto& owner = m_keyOwner[index];
    switch(event.action)
    {
        case KeyAction::Pressed:
            if(owner != InputOwner::None)
                return;
            owner = CaptureKeyboard() ? InputOwner::UI : InputOwner::App;
            if(owner == InputOwner::App)
            {
                m_state.m_keysDown.set(index);
                m_state.m_keysPressed.set(index);
                m_eventManager.Dispatch(event);
            }
            break;
        case KeyAction::Repeated:
            if(owner == InputOwner::App)
                m_eventManager.Dispatch(event);
            break;
        case KeyAction::Released:
            // A physical release always ends suppression, even while the UI owns the keyboard.
            owner = InputOwner::None;
            SynthesizeKeyRelease(event.key);
            break;
    }
}

void InputTracker::DispatchOne(const MouseMoveEvent& event)
{
    if(m_focusLost)
    {
        return;
    }

    if(CurrentMouseOwner() == InputOwner::UI)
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
        if(m_buttonOwner[index] != InputOwner::None)
            return;
        const bool captured  = m_filter && m_filter->CaptureMouseAt(event.position);
        m_buttonOwner[index] = captured ? InputOwner::UI : InputOwner::App;
        if(!captured)
        {
            m_state.m_mousePosition = event.position;
            m_state.m_mouseDown.set(index);
            m_state.m_mousePressed.set(index);
            m_eventManager.Dispatch(event);
        }
        return;
    }

    m_buttonOwner[index] = InputOwner::None;
    if(m_state.m_mouseDown.test(index))
    {
        m_state.m_mousePosition = event.position;
        SynthesizeButtonRelease(event.button);
    }
}

void InputTracker::DispatchOne(const MouseWheelEvent& event)
{
    if(m_focusLost || CurrentMouseOwner() == InputOwner::UI)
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

    const auto id = event.id;
    if(std::find(m_uiTouches.begin(), m_uiTouches.end(), id) != m_uiTouches.end()
       || std::any_of(m_state.m_touches.begin(), m_state.m_touches.end(),
                      [id](const auto& touch) { return touch.id == id; }))
        return;
    if(CaptureTouch(id, event.position))
    {
        m_uiTouches.push_back(id);
        return;
    }
    m_state.m_touches.push_back(TouchPoint{id, event.position, event.position, {}, true});
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const TouchMoveEvent& event)
{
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

bool InputTracker::RemoveTouch(uint64_t id)
{
    if(std::erase(m_uiTouches, id))
        return false;
    return std::erase_if(m_state.m_touches, [id](const auto& touch) { return touch.id == id; }) != 0;
}

void InputTracker::DispatchOne(const TouchUpEvent& event)
{
    if(RemoveTouch(event.id))
        m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const TouchCancelEvent& event)
{
    if(RemoveTouch(event.id))
        m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const WindowFocusEvent& event)
{
    m_state.m_focused = event.focused;
    m_focusLost       = !event.focused;
    if(m_focusLost)
    {
        m_keyOwner.fill(InputOwner::None);
        m_buttonOwner.fill(InputOwner::None);
        m_state.m_keysPressed.reset();
        m_state.m_mousePressed.reset();
        m_state.m_mouseDelta      = {};
        m_state.m_mouseWheelDelta = {};
        m_ignoreNextDelta         = false;
        for(size_t i = 0; i < KeyCount; ++i)
            SynthesizeKeyRelease(static_cast<Key>(i));
        for(size_t i = 0; i < MouseButtonCount; ++i)
            SynthesizeButtonRelease(static_cast<MouseButton>(i));
        m_uiTouches.clear();
        while(!m_state.m_touches.empty())
        {
            const auto id = m_state.m_touches.back().id;
            m_state.m_touches.pop_back();
            m_eventManager.Dispatch(TouchCancelEvent{id});
        }
    }
    m_eventManager.Dispatch(event);
}

void InputTracker::DispatchOne(const WindowResizeEvent& event)
{
    m_state.m_windowSize = math::vec2{static_cast<float>(event.width), static_cast<float>(event.height)};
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

void InputTracker::ResetPendingWindowState(bool focused, uint32_t width, uint32_t height)
{
    m_pending.clear();
    Process(WindowFocusEvent{false});
    Process(WindowResizeEvent{width, height});
    if(focused)
        Process(WindowFocusEvent{true});
}

void InputTracker::DispatchCurrentState(float deltaSeconds)
{
    ReconcileCapture();

    for(const PendingEvent& pending : m_pending)
    {
        std::visit([this](const auto& event) { DispatchOne(event); }, pending);
        if(std::holds_alternative<WindowCloseEvent>(pending))
            return;
    }

    m_eventManager.Dispatch(InputStateEvent{m_state, deltaSeconds});
}

}  // namespace spark::event
