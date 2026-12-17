#pragma once

#include <string>
#include <type_traits>
#include <vector>

#include "event/event_manager.h"

namespace spark::event::test {

struct PanelEvent
{
    bool visible;
};

// Same layout as PanelEvent but a distinct type: must not cross-deliver.
struct OtherPanelEvent
{
    bool visible;
};

struct ValueEvent
{
    int value;
};

struct BorrowedEvent
{
    const std::string& text;
};

// Defined in event_manager_test_tu2.cpp: uses the same PanelEvent type from a
// different translation unit to prove the type key is program-wide unique.
EventSubscription SubscribeFromOtherTranslationUnit(EventManager& manager, std::vector<int>& order);

}  // namespace spark::event::test

namespace spark::event {

template <>
struct Enqueueable<test::BorrowedEvent> : std::false_type
{
};

}  // namespace spark::event
