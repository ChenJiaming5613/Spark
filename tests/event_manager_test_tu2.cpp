#include "event_test_types.h"

namespace spark::event::test {

EventSubscription SubscribeFromOtherTranslationUnit(EventManager& manager, std::vector<int>& order)
{
    return manager.Subscribe<PanelEvent>([&order](const PanelEvent&) { order.push_back(2); });
}

}  // namespace spark::event::test
