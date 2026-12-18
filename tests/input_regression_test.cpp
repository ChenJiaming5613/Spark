#include <catch2/catch_test_macros.hpp>
#include "math/math.h"
#include "input/input_tracker.h"
#include "camera/fly_camera_controller_input.h"

using namespace spark;
using namespace spark::event;
using namespace spark::input;
namespace {
struct InputFixture : InputFilter
{
    EventManager manager;
    InputTracker tracker{manager};
    InputState   state;
    EventSubscription snapshot = manager.Subscribe<InputStateEvent>([this](const auto& frame) { state = *frame.state; });
    bool                                    locked      = false;
    bool                                    mouse       = false;
    bool                                    useRegions  = false;
    bool                                    keyboard    = false;
    bool                                    allowChange = true;
    std::vector<bool>                       requests;
    spark::camera::FlyCameraControllerInput fly{manager};
    MouseButtonEvent                        down{MouseButton::Right, true, {}};
    MouseButtonEvent                        up{MouseButton::Right, false, {}};

    InputFixture()
    {
        tracker.SeedWindowState(true, {800, 600});
        tracker.SetInputFilter(this);
    }

    bool CaptureKeyboard() const override { return keyboard; }
    bool CaptureMouse() const override { return mouse; }
    bool CaptureMouseAt(math::vec2 p) const override { return useRegions ? p.x < 100.F : mouse; }
    bool CaptureTouch(uint64_t, math::vec2) const override { return false; }
    bool SetMode(bool enabled)
    {
        requests.push_back(enabled);
        if(allowChange)
        {
            locked = enabled;
            tracker.SetRelativeMouseEnabled(enabled);
        }
        return allowChange;
    }

    template <class... Events>
    auto Frame(const Events&... events)
    {
        tracker.BeginFrame();
        (tracker.Process(events), ...);
        tracker.DispatchCurrentState(0.016F);
        if(fly.WantsRelativeMouseMode() != fly.IsRelativeMouseEnabled())
            SetMode(fly.WantsRelativeMouseMode());
        return fly.GetControlInput();
    }
};
}  // namespace

TEST_CASE_METHOD(InputFixture, "R01 First press after focus regain", "[input]")
{
    Frame(WindowFocusEvent{false});
    Frame(WindowFocusEvent{true});
    Frame(KeyEvent{Key::W, KeyAction::Pressed});
    REQUIRE(state.IsKeyDown(Key::W));
}

TEST_CASE_METHOD(InputFixture, "R02 Right release after focus regain", "[input]")
{
    Frame(WindowFocusEvent{false});
    Frame(WindowFocusEvent{true});
    Frame(down);
    Frame(up);
    REQUIRE_FALSE(state.IsMouseButtonDown(MouseButton::Right));
    REQUIRE(state.IsMouseButtonReleased(MouseButton::Right));
}

TEST_CASE_METHOD(InputFixture, "R04 Fast click within a frame", "[input]")
{
    Frame(down, up);
    Frame();
    REQUIRE_FALSE(locked);
    REQUIRE(requests.empty());
}

TEST_CASE_METHOD(InputFixture, "R05 Right click across two frames", "[input]")
{
    Frame(down);
    Frame(up);
    REQUIRE_FALSE(locked);
    REQUIRE(requests == std::vector<bool>{true, false});
}

TEST_CASE_METHOD(InputFixture, "R06 Touch pressed is an edge", "[input]")
{
    Frame(TouchDownEvent{1, {50, 50}});
    Frame();
    REQUIRE(state.GetTouches().size() == 1);
    REQUIRE_FALSE(state.GetTouches()[0].pressed);
    REQUIRE(state.GetTouches()[0].delta == math::vec2(0));
}

TEST_CASE_METHOD(InputFixture, "R07 New finger resets the joystick without an idle frame", "[input]")
{
    Frame(TouchDownEvent{1, {50, 50}});
    auto input = Frame(TouchUpEvent{1, {50, 50}}, TouchDownEvent{2, {240, 50}});
    REQUIRE(input.move == math::vec3(0));
}

TEST_CASE_METHOD(InputFixture, "R08 Wheel before release retains drag ownership", "[input]")
{
    int  wheels = 0;
    auto sub    = manager.Subscribe<MouseWheelEvent>([&](const auto&) { ++wheels; });
    Frame(down);
    mouse = true;
    Frame(MouseWheelEvent{{0, 1}}, up);
    REQUIRE(state.GetMouseWheelDelta().y == 1);
    REQUIRE(wheels == 1);
    REQUIRE_FALSE(state.IsMouseButtonDown(MouseButton::Right));
}

TEST_CASE_METHOD(InputFixture, "UI capture does not resurrect a held key", "[input]")
{
    const KeyEvent press{Key::W, KeyAction::Pressed};
    Frame(press);
    keyboard = true;
    Frame();
    REQUIRE(state.IsKeyReleased(Key::W));
    keyboard = false;
    Frame(KeyEvent{Key::W, KeyAction::Repeated});
    REQUIRE_FALSE(state.IsKeyDown(Key::W));
    Frame(KeyEvent{Key::W, KeyAction::Released});
    REQUIRE_FALSE(state.IsKeyReleased(Key::W));
    Frame(press);
    REQUIRE(state.IsKeyPressed(Key::W));
}

TEST_CASE_METHOD(InputFixture, "Same-frame presses use their own coordinates", "[input]")
{
    useRegions = true;
    mouse      = true;
    int  count = 0;
    auto sub   = manager.Subscribe<MouseButtonEvent>([&](const auto& event) {
        CHECK(event.button == MouseButton::Right);
        CHECK(event.pressed == (count == 0));
        ++count;
    });
    Frame(down, MouseMoveEvent{{110, 10}, {110, 10}}, up, MouseButtonEvent{MouseButton::Right, true, {110, 10}});
    REQUIRE(count == 1);
    REQUIRE(state.GetMouseDelta() == math::vec2(0));
    Frame(up);
    REQUIRE(count == 2);
}

TEST_CASE_METHOD(InputFixture, "Mouse request failures do not enable movement or hide a lock", "[input]")
{
    allowChange = false;
    Frame(down, KeyEvent{Key::W, KeyAction::Pressed});
    REQUIRE(Frame().move == math::vec3(0));
    REQUIRE(requests.size() == 1);
    Frame(up);
    allowChange = true;
    Frame(down);
    REQUIRE(Frame().move.z == 1);
    allowChange = false;
    REQUIRE(Frame(up).move == math::vec3(0));
    REQUIRE(locked);
    allowChange = true;
    Frame();
    REQUIRE_FALSE(locked);
}

TEST_CASE_METHOD(InputFixture, "Touch roles use origin and reset on reused IDs", "[input]")
{
    auto input = Frame(TouchDownEvent{1, {390, 300}}, TouchMoveEvent{1, {500, 300}, {110, 0}});
    REQUIRE(input.move.x > 0.F);
    REQUIRE(input.lookDelta == math::vec2(0));
    Frame(TouchCancelEvent{1}, TouchDownEvent{1, {110, 300}});
    REQUIRE(fly.GetVirtualJoystick().GetState().center == math::vec2{110, 300});
    input = Frame(TouchUpEvent{1, {110, 300}}, TouchDownEvent{1, {500, 300}}, TouchMoveEvent{1, {495, 300}, {-5, 0}});
    REQUIRE(input.lookDelta.x < 0.F);
    REQUIRE_FALSE(fly.GetVirtualJoystick().GetState().active);
}

TEST_CASE_METHOD(InputFixture, "Suspension drops stale gestures and close has no extra state event", "[input]")
{
    Frame(TouchDownEvent{1, {300, 300}}, KeyEvent{Key::W, KeyAction::Pressed});
    int  cancels = 0, states = 0, closes = 0;
    auto cancel = manager.Subscribe<TouchCancelEvent>([&](const auto& event) {
        CHECK(event.id == 1);
        ++cancels;
    });
    auto tick   = manager.Subscribe<InputStateEvent>([&](const auto&) { ++states; });
    auto close  = manager.Subscribe<WindowCloseEvent>([&](const auto&) { ++closes; });
    tracker.BeginFrame();
    tracker.ResetPendingWindowState(false, 0, 0);
    tracker.Process(MouseWheelEvent{{0, 1}});
    tracker.Process(down);
    tracker.ResetPendingWindowState(true, 1024, 768);
    tracker.DispatchCurrentState(0.F);
    REQUIRE(cancels == 1);
    REQUIRE(state.GetTouches().empty());
    REQUIRE(state.IsFocused());
    REQUIRE(state.GetWindowSize() == math::vec2{1024, 768});
    REQUIRE_FALSE(state.IsKeyDown(Key::W));
    REQUIRE_FALSE(state.IsMouseButtonDown(MouseButton::Right));
    REQUIRE(state.GetMouseWheelDelta() == math::vec2(0));
    Frame(WindowCloseEvent{});
    REQUIRE(states == 1);
    REQUIRE(closes == 1);
}
