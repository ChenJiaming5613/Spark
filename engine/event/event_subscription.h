#pragma once

#include <cstdint>

namespace spark::event {

class EventManager;

// RAII handle for a single subscription. Empty after default construction and
// after being moved from. EventManager must outlive all of its subscriptions.
class EventSubscription
{
public:
    EventSubscription() = default;
    ~EventSubscription();

    EventSubscription(EventSubscription&& other) noexcept;
    EventSubscription& operator=(EventSubscription&& other) noexcept;
    EventSubscription(const EventSubscription&)            = delete;
    EventSubscription& operator=(const EventSubscription&) = delete;

    void               Unsubscribe();
    [[nodiscard]] bool IsSubscribed() const;

private:
    friend class EventManager;

    EventSubscription(EventManager* manager, const void* typeKey, uint64_t subscriptionId);

    EventManager* m_manager = nullptr;
    const void*   m_typeKey = nullptr;
    uint64_t      m_id      = 0;
};

}  // namespace spark::event
