#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "event/event_manager.h"
#include "event/input_events.h"
#include "event/input_filter.h"
#include "event/input_tracker.h"
#include "event/virtual_joystick.h"

using namespace spark::event;

namespace {

class FakeFilter final : public InputFilter
{
public:
    bool keyboard = false;
    bool mouse    = false;

    std::unordered_map<uint64_t, bool> touchOwners;  // true = UI captured

    [[nodiscard]] bool CaptureKeyboard() const override { return keyboard; }
    [[nodiscard]] bool CaptureMouse() const override { return mouse; }
    [[nodiscard]] bool CaptureTouch(uint64_t id, glm::vec2) const override
    {
        auto it = touchOwners.find(id);
        return it != touchOwners.end() && it->second;
    }
};

}  // namespace

TEST_CASE("InputTracker reports per-frame edges and publishes one state event", "[input]")
{
    EventManager manager;
    InputTracker tracker(manager);

    int  stateEvents = 0;
    auto stateSub    = manager.Subscribe<InputStateEvent>([&](const InputStateEvent&) { ++stateEvents; });

    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Pressed});
    tracker.Process(KeyEvent{Key::W, KeyAction::Repeated});
    tracker.Process(KeyEvent{Key::W, KeyAction::Released});
    tracker.DispatchCurrentState(0.016F);

    REQUIRE(tracker.GetState().IsKeyPressed(Key::W));
    REQUIRE(tracker.GetState().IsKeyReleased(Key::W));
    REQUIRE_FALSE(tracker.GetState().IsKeyDown(Key::W));
    REQUIRE(stateEvents == 1);

    tracker.BeginFrame();
    tracker.DispatchCurrentState(0.016F);
    REQUIRE_FALSE(tracker.GetState().IsKeyPressed(Key::W));
    REQUIRE_FALSE(tracker.GetState().IsKeyReleased(Key::W));
    REQUIRE(stateEvents == 2);
}

TEST_CASE("InputTracker accumulates mouse deltas within a frame only", "[input]")
{
    EventManager manager;
    InputTracker tracker(manager);

    tracker.BeginFrame();
    tracker.Process(MouseButtonEvent{MouseButton::Right, true, {10.F, 10.F}});
    tracker.Process(MouseMoveEvent{{12.F, 13.F}, {2.F, 3.F}});
    tracker.Process(MouseMoveEvent{{16.F, 14.F}, {4.F, 1.F}});
    tracker.DispatchCurrentState(0.016F);

    REQUIRE(tracker.GetState().GetMouseDelta() == glm::vec2{6.F, 4.F});

    tracker.BeginFrame();
    tracker.DispatchCurrentState(0.016F);
    REQUIRE(tracker.GetState().GetMouseDelta() == glm::vec2{0.F});
}

TEST_CASE("Keyboard capture suppresses keys and keeps suppression until re-press", "[input]")
{
    EventManager manager;
    InputTracker tracker(manager);
    FakeFilter   filter;

    std::vector<KeyAction> delivered;
    auto keySub = manager.Subscribe<KeyEvent>([&](const KeyEvent& e) { delivered.push_back(e.action); });

    tracker.SetInputFilter(&filter);

    // W delivered to the app while UI is not capturing.
    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Pressed});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(delivered == std::vector<KeyAction>{KeyAction::Pressed});
    REQUIRE(tracker.GetState().IsKeyDown(Key::W));

    // UI starts capturing; even with no new event, one synthetic release is emitted.
    filter.keyboard = true;
    tracker.BeginFrame();
    tracker.DispatchCurrentState(0.F);
    REQUIRE(delivered == std::vector<KeyAction>{KeyAction::Pressed, KeyAction::Released});
    REQUIRE_FALSE(tracker.GetState().IsKeyDown(Key::W));

    // Physical release while captured is blocked.
    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Released});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(delivered.size() == 2);

    // UI releases capture while the key is still physically held: still suppressed.
    filter.keyboard = false;
    tracker.BeginFrame();
    tracker.DispatchCurrentState(0.F);
    REQUIRE_FALSE(tracker.GetState().IsKeyDown(Key::W));

    // A fresh press works again.
    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Released});
    tracker.Process(KeyEvent{Key::W, KeyAction::Pressed});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(tracker.GetState().IsKeyDown(Key::W));
}

TEST_CASE("Key pressed over UI is suppressed and its release does not leak", "[input]")
{
    EventManager manager;
    InputTracker tracker(manager);
    FakeFilter   filter;
    filter.keyboard = true;

    int  keyEvents = 0;
    auto keySub    = manager.Subscribe<KeyEvent>([&](const KeyEvent&) { ++keyEvents; });
    tracker.SetInputFilter(&filter);

    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Pressed});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(keyEvents == 0);
    REQUIRE_FALSE(tracker.GetState().IsKeyDown(Key::W));

    filter.keyboard = false;
    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Released});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(keyEvents == 0);
}

TEST_CASE("Mouse capture blocks UI clicks but preserves an app-owned drag across panels", "[input]")
{
    EventManager manager;
    InputTracker tracker(manager);
    FakeFilter   filter;

    int  mouseDown = 0;
    auto buttonSub = manager.Subscribe<MouseButtonEvent>([&](const MouseButtonEvent& e) {
        if(e.pressed)
            ++mouseDown;
    });
    int  moves     = 0;
    auto moveSub   = manager.Subscribe<MouseMoveEvent>([&](const MouseMoveEvent&) { ++moves; });
    tracker.SetInputFilter(&filter);

    // Right press over UI: no business press, no delta.
    filter.mouse = true;
    tracker.BeginFrame();
    tracker.Process(MouseButtonEvent{MouseButton::Right, true, {20.F, 20.F}});
    tracker.Process(MouseMoveEvent{{25.F, 22.F}, {5.F, 2.F}});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(mouseDown == 0);
    REQUIRE(moves == 0);
    REQUIRE(tracker.GetState().GetMouseDelta() == glm::vec2{0.F});

    // Release the UI click.
    tracker.BeginFrame();
    tracker.Process(MouseButtonEvent{MouseButton::Right, false, {25.F, 22.F}});
    tracker.DispatchCurrentState(0.F);

    // Right press in viewport: app owns the drag.
    filter.mouse = false;
    tracker.BeginFrame();
    tracker.Process(MouseButtonEvent{MouseButton::Right, true, {200.F, 200.F}});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(mouseDown == 1);

    // UI captures mid-drag: the app-owned drag still delivers moves.
    filter.mouse = true;
    tracker.BeginFrame();
    tracker.Process(MouseMoveEvent{{240.F, 200.F}, {40.F, 0.F}});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(moves == 1);
    REQUIRE(tracker.GetState().GetMouseDelta() == glm::vec2{40.F, 0.F});
}

TEST_CASE("Touch ownership is per id and never truncated", "[input]")
{
    EventManager manager;
    InputTracker tracker(manager);
    FakeFilter   filter;

    const uint64_t appId     = 0x1'0000'0001ULL;  // low 32 bits collide with uiId
    const uint64_t uiId      = 0x0000'0001ULL;
    filter.touchOwners[uiId] = true;

    int  downs     = 0;
    int  cancels   = 0;
    auto downSub   = manager.Subscribe<TouchDownEvent>([&](const TouchDownEvent&) { ++downs; });
    auto cancelSub = manager.Subscribe<TouchCancelEvent>([&](const TouchCancelEvent&) { ++cancels; });
    tracker.SetInputFilter(&filter);

    tracker.BeginFrame();
    tracker.Process(TouchDownEvent{appId, {100.F, 400.F}});
    tracker.Process(TouchDownEvent{uiId, {20.F, 20.F}});
    tracker.DispatchCurrentState(0.F);

    REQUIRE(downs == 1);
    REQUIRE(tracker.GetState().GetTouches().size() == 1);
    REQUIRE(tracker.GetState().GetTouches()[0].id == appId);

    // UI touch moving/cancelling must not affect business touches.
    tracker.BeginFrame();
    tracker.Process(TouchMoveEvent{uiId, {30.F, 30.F}, {10.F, 10.F}});
    tracker.Process(TouchCancelEvent{uiId});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(cancels == 0);
    REQUIRE(tracker.GetState().GetTouches().size() == 1);

    // App touch cancel removes it.
    tracker.BeginFrame();
    tracker.Process(TouchCancelEvent{appId});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(cancels == 1);
    REQUIRE(tracker.GetState().GetTouches().empty());
}

TEST_CASE("Focus loss releases held input and clears accumulated state", "[input]")
{
    EventManager manager;
    InputTracker tracker(manager);

    auto keySub    = manager.Subscribe<KeyEvent>([](const KeyEvent&) {});
    auto buttonSub = manager.Subscribe<MouseButtonEvent>([](const MouseButtonEvent&) {});

    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Pressed});
    tracker.Process(MouseButtonEvent{MouseButton::Right, true, {10.F, 10.F}});
    tracker.Process(MouseMoveEvent{{12.F, 12.F}, {2.F, 2.F}});
    tracker.DispatchCurrentState(0.F);

    REQUIRE(tracker.GetState().IsKeyDown(Key::W));
    REQUIRE(tracker.GetState().IsMouseButtonDown(MouseButton::Right));

    tracker.BeginFrame();
    tracker.Process(WindowFocusEvent{false});
    tracker.DispatchCurrentState(0.F);

    REQUIRE_FALSE(tracker.GetState().IsKeyDown(Key::W));
    REQUIRE_FALSE(tracker.GetState().IsMouseButtonDown(MouseButton::Right));
    REQUIRE_FALSE(tracker.GetState().IsFocused());
    REQUIRE(tracker.GetState().GetMouseDelta() == glm::vec2{0.F});
    REQUIRE_FALSE(tracker.GetState().IsRelativeMouseEnabled());

    // Repeated/move events after focus loss are ignored until focus is regained.
    tracker.BeginFrame();
    tracker.Process(KeyEvent{Key::W, KeyAction::Repeated});
    tracker.DispatchCurrentState(0.F);
    REQUIRE_FALSE(tracker.GetState().IsKeyDown(Key::W));

    tracker.BeginFrame();
    tracker.Process(WindowFocusEvent{true});
    tracker.DispatchCurrentState(0.F);
    REQUIRE(tracker.GetState().IsFocused());
}

TEST_CASE("VirtualJoystick maps screen directions, dead zone and rim, resets on idle", "[input]")
{
    VirtualJoystick joystick;
    const glm::vec2 window{800.F, 600.F};  // radius = clamp(0.15*600, 40, 120) = 90

    TouchPoint touch;
    touch.id            = 1;
    touch.startPosition = {100.F, 300.F};
    touch.position      = touch.startPosition;
    touch.pressed       = true;

    joystick.Update(&touch, window);
    REQUIRE(joystick.GetValue() == glm::vec2{0.F});
    REQUIRE(joystick.GetState().active);

    // Full deflections: x strafes right, screen-up (-y) becomes forward (+y value).
    touch.position = {190.F, 300.F};
    joystick.Update(&touch, window);
    REQUIRE(joystick.GetValue().x == Catch::Approx(1.F).margin(1e-4F));
    REQUIRE(joystick.GetValue().y == Catch::Approx(0.F).margin(1e-4F));

    touch.startPosition = {100.F, 300.F};
    touch.position      = {100.F, 210.F};
    joystick.Reset();
    joystick.Update(&touch, window);
    REQUIRE(joystick.GetValue().y == Catch::Approx(1.F).margin(1e-4F));

    // Inside the 8% dead zone (radius 90 -> ~7.2) produces zero.
    joystick.Reset();
    touch.startPosition = {100.F, 300.F};
    touch.position      = {100.F, 295.F};
    joystick.Update(&touch, window);
    REQUIRE(joystick.GetValue() == glm::vec2{0.F});

    // Past the rim clamps to 1 and pulls the center along.
    joystick.Reset();
    touch.position = {100.F, -200.F};
    joystick.Update(&touch, window);
    REQUIRE(glm::length(joystick.GetValue()) <= 1.0001F);

    // Partial deflection is between 0 and 1.
    joystick.Reset();
    touch.position = {100.F, 270.F};
    joystick.Update(&touch, window);
    REQUIRE(joystick.GetValue().y > 0.F);
    REQUIRE(joystick.GetValue().y < 1.F);

    // Idle resets value and restores the center hint at {2r, height - 2r}.
    joystick.Update(nullptr, window);
    REQUIRE_FALSE(joystick.GetState().active);
    REQUIRE(joystick.GetValue() == glm::vec2{0.F});
    REQUIRE(joystick.GetState().center == glm::vec2{180.F, 420.F});
}
