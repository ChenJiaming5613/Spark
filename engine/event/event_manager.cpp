#include "event_manager.h"

#include <algorithm>

namespace spark::event {

EventSubscription::EventSubscription(EventManager* manager, const void* typeKey, uint64_t subscriptionId)
    : m_manager(manager)
    , m_typeKey(typeKey)
    , m_id(subscriptionId)
{
}

EventSubscription::~EventSubscription()
{
    Unsubscribe();
}

EventSubscription::EventSubscription(EventSubscription&& other) noexcept
    : m_manager(other.m_manager)
    , m_typeKey(other.m_typeKey)
    , m_id(other.m_id)
{
    other.m_manager = nullptr;
    other.m_typeKey = nullptr;
    other.m_id      = 0;
}

EventSubscription& EventSubscription::operator=(EventSubscription&& other) noexcept
{
    if(this != &other)
    {
        Unsubscribe();
        m_manager       = other.m_manager;
        m_typeKey       = other.m_typeKey;
        m_id            = other.m_id;
        other.m_manager = nullptr;
        other.m_typeKey = nullptr;
        other.m_id      = 0;
    }
    return *this;
}

void EventSubscription::Unsubscribe()
{
    if(m_manager)
    {
        m_manager->Unsubscribe(m_id);
        m_manager = nullptr;
        m_typeKey = nullptr;
        m_id      = 0;
    }
}

bool EventSubscription::IsSubscribed() const
{
    return m_manager != nullptr;
}

EventManager::DispatchScope::DispatchScope(EventManager& manager)
    : manager(manager)
{
    ++manager.m_dispatchDepth;
}

EventManager::DispatchScope::~DispatchScope()
{
    if(--manager.m_dispatchDepth == 0)
    {
        manager.FlushAndCompact();
    }
}

void EventManager::Unsubscribe(uint64_t id)
{
    auto it = m_slotById.find(id);
    if(it == m_slotById.end())
    {
        return;
    }

    detail::HandlerSlot* slot = it->second;
    slot->active              = false;
    m_slotById.erase(it);

    if(m_dispatchDepth == 0)
    {
        FlushAndCompact();
    }
}

void EventManager::FlushAndCompact()
{
    // Pending subscriptions become visible only after the outermost dispatch
    // returns. Drop any that were cancelled while still pending.
    for(auto& pending : m_pendingAdds)
    {
        if(pending.slot && pending.slot->active)
        {
            m_slots.push_back(std::move(pending.slot));
        }
    }
    m_pendingAdds.clear();

    m_slots.erase(std::remove_if(m_slots.begin(), m_slots.end(),
                                 [](const std::unique_ptr<detail::HandlerSlot>& slot) { return !slot || !slot->active; }),
                  m_slots.end());
}

void EventManager::DispatchQueued()
{
    if(m_draining)
    {
        return;
    }
    m_draining = true;

    std::deque<std::unique_ptr<detail::QueueNode>> batch;
    batch.swap(m_queue);

    for(auto& node : batch)
    {
        if(node)
        {
            node->DispatchTo(*this);
        }
    }

    m_draining = false;
}

void EventManager::ClearQueued()
{
    m_queue.clear();
}

}  // namespace spark::event
