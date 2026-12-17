#include <catch2/catch_test_macros.hpp>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "event_test_types.h"
#include "event/input_events.h"

using namespace spark::event;

template <class E>
concept CanEnqueue = requires(EventManager manager, E event) { manager.Enqueue(event); };

TEST_CASE("EventManager delivers by type in registration order across translation units", "[event]")
{
    EventManager     manager;
    std::vector<int> order;

    auto first = manager.Subscribe<test::PanelEvent>([&order](const test::PanelEvent&) { order.push_back(1); });
    auto cross = test::SubscribeFromOtherTranslationUnit(manager, order);
    auto other = manager.Subscribe<test::OtherPanelEvent>([&order](const test::OtherPanelEvent&) { order.push_back(99); });

    manager.Dispatch(test::PanelEvent{true});
    REQUIRE(order == std::vector<int>{1, 2});

    // Same-layout distinct type must not cross-deliver.
    manager.Dispatch(test::OtherPanelEvent{true});
    REQUIRE(order == std::vector<int>{1, 2, 99});
}

TEST_CASE("EventSubscription supports move, overwrite and idempotent unsubscribe", "[event]")
{
    EventManager     manager;
    std::vector<int> calls;

    auto a = manager.Subscribe<test::ValueEvent>([&calls](const test::ValueEvent&) { calls.push_back(1); });
    auto b = manager.Subscribe<test::ValueEvent>([&calls](const test::ValueEvent&) { calls.push_back(2); });

    manager.Dispatch(test::ValueEvent{0});
    REQUIRE(calls == std::vector<int>{1, 2});

    auto moved = std::move(a);
    REQUIRE_FALSE(a.IsSubscribed());
    REQUIRE(moved.IsSubscribed());

    // Move assignment unsubscribes the previous target (a's callback "1").
    moved = std::move(b);
    REQUIRE_FALSE(b.IsSubscribed());
    manager.Dispatch(test::ValueEvent{0});
    REQUIRE(calls == std::vector<int>{1, 2, 2});

    moved.Unsubscribe();
    moved.Unsubscribe();  // idempotent
    REQUIRE_FALSE(moved.IsSubscribed());
    manager.Dispatch(test::ValueEvent{0});
    REQUIRE(calls == std::vector<int>{1, 2, 2});

    // Scope exit unsubscribes.
    {
        auto scoped = manager.Subscribe<test::ValueEvent>([&calls](const test::ValueEvent&) { calls.push_back(3); });
    }
    manager.Dispatch(test::ValueEvent{0});
    REQUIRE(calls == std::vector<int>{1, 2, 2});
}

TEST_CASE("Unsubscribe during dispatch skips pending slots and defers new ones", "[event]")
{
    EventManager      manager;
    std::vector<int>  order;
    EventSubscription cancelB;
    EventSubscription added;
    bool              addedFired = false;
    bool              nestedDone = false;

    auto a  = manager.Subscribe<test::ValueEvent>([&](const test::ValueEvent& e) {
        order.push_back(e.value);
        if(!nestedDone)
        {
            nestedDone = true;
            cancelB.Unsubscribe();
            added = manager.Subscribe<test::ValueEvent>([&](const test::ValueEvent&) { addedFired = true; });
            // Nested dispatch: must not see the newly added subscription.
            manager.Dispatch(test::ValueEvent{100});
        }
    });
    cancelB = manager.Subscribe<test::ValueEvent>([&](const test::ValueEvent& e) { order.push_back(e.value + 10); });

    manager.Dispatch(test::ValueEvent{1});
    // Outer A fires (1), cancels B, adds C, nested sees only A (100). C not visible yet.
    REQUIRE(order == std::vector<int>{1, 100});
    REQUIRE_FALSE(addedFired);

    manager.Dispatch(test::ValueEvent{2});
    // A fires (2); nestedDone prevents further nesting; C is now visible and fires.
    REQUIRE(order == std::vector<int>{1, 100, 2});
    REQUIRE(addedFired);
}

TEST_CASE("Deferred queue is FIFO, cross-type and re-entrant safe", "[event]")
{
    EventManager     manager;
    std::vector<int> order;

    auto valueSub = manager.Subscribe<test::ValueEvent>([&](const test::ValueEvent& e) {
        order.push_back(e.value);
        if(e.value == 1)
        {
            manager.Enqueue(test::ValueEvent{3});
        }
    });
    auto panelSub = manager.Subscribe<test::PanelEvent>([&](const test::PanelEvent&) { order.push_back(50); });

    manager.Enqueue(test::ValueEvent{1});
    manager.Enqueue(test::PanelEvent{true});
    manager.Enqueue(test::ValueEvent{2});

    // Nothing dispatched until DispatchQueued.
    REQUIRE(order.empty());

    manager.DispatchQueued();
    // FIFO: 1 (enqueues 3 for next batch), 50, 2. The 3 stays for next batch.
    REQUIRE(order == std::vector<int>{1, 50, 2});

    manager.DispatchQueued();
    REQUIRE(order == std::vector<int>{1, 50, 2, 3});

    // ClearQueued only drops not-yet-started events.
    manager.Enqueue(test::ValueEvent{7});
    manager.Enqueue(test::ValueEvent{8});
    manager.ClearQueued();
    manager.DispatchQueued();
    REQUIRE(order == std::vector<int>{1, 50, 2, 3});
}

TEST_CASE("Events with borrowed state cannot be enqueued", "[event]")
{
    STATIC_REQUIRE_FALSE(CanEnqueue<test::BorrowedEvent>);
    STATIC_REQUIRE(CanEnqueue<test::ValueEvent>);
}

TEST_CASE("IEvent uses exact dynamic type, including nested cross-bucket dispatch", "[event]")
{
    STATIC_REQUIRE_FALSE(CanEnqueue<int>);
    STATIC_REQUIRE_FALSE(CanEnqueue<IEvent>);
    STATIC_REQUIRE_FALSE(CanEnqueue<InputStateEvent>);
    EventManager      manager;
    EventSubscription outer, added;
    int               calls = 0;
    outer                   = manager.Subscribe<test::PanelEvent>([&](const test::PanelEvent&) {
        outer.Unsubscribe();
        added          = manager.Subscribe<test::ValueEvent>([&](const auto&) { ++calls; });
        auto cancelled = manager.Subscribe<test::ValueEvent>([&](const auto&) { calls += 100; });
        cancelled.Unsubscribe();
        manager.Dispatch(test::ValueEvent{0});
    });
    const test::PanelEvent panel{true};
    const IEvent&          base = panel;
    manager.Dispatch(base);
    REQUIRE_FALSE(outer.IsSubscribed());
    REQUIRE(calls == 0);
    manager.Dispatch(test::ValueEvent{1});
    REQUIRE(calls == 1);
}

TEST_CASE("Queue owns move-only event payloads and rejects recursive drains", "[event]")
{
    struct Payload final : IEvent
    {
        explicit Payload(int value)
            : number(std::make_unique<int>(value))
        {
        }
        std::unique_ptr<int> number;
    };
    EventManager     manager;
    std::vector<int> values;
    auto             sub = manager.Subscribe<Payload>([&](const Payload& event) {
        values.push_back(*event.number);
        if(*event.number == 1)
        {
            manager.Enqueue(Payload{3});
            manager.DispatchQueued();
            manager.ClearQueued();
        }
    });
    manager.Enqueue(Payload{1});
    manager.Enqueue(Payload{2});
    manager.DispatchQueued();
    manager.DispatchQueued();
    REQUIRE(values == std::vector<int>{1, 2});
}
