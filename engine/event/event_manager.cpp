#include "event_manager.h"

#include <algorithm>

namespace spark::event {

EventSubscription::EventSubscription(EventManager* manager, std::type_index type, uint64_t subscriptionId)
    : m_eventManager(manager)
    , m_eventType(type)
    , m_subscriptionId(subscriptionId)
{
}

EventSubscription::~EventSubscription()
{
    Unsubscribe();
}

EventSubscription::EventSubscription(EventSubscription&& other) noexcept
    : m_eventManager(other.m_eventManager)
    , m_eventType(other.m_eventType)
    , m_subscriptionId(other.m_subscriptionId)
{
    other.m_eventManager   = nullptr;
    other.m_eventType      = typeid(void);
    other.m_subscriptionId = 0;
}

EventSubscription& EventSubscription::operator=(EventSubscription&& other) noexcept
{
    if(this != &other)
    {
        Unsubscribe();
        m_eventManager         = other.m_eventManager;
        m_eventType            = other.m_eventType;
        m_subscriptionId       = other.m_subscriptionId;
        other.m_eventManager   = nullptr;
        other.m_eventType      = typeid(void);
        other.m_subscriptionId = 0;
    }
    return *this;
}

void EventSubscription::Unsubscribe()
{
    if(m_eventManager != nullptr)
    {
        m_eventManager->Unsubscribe(m_eventType, m_subscriptionId);
        m_eventManager   = nullptr;
        m_eventType      = typeid(void);
        m_subscriptionId = 0;
    }
}

bool EventSubscription::IsSubscribed() const
{
    return m_eventManager != nullptr;
}

EventManager::DispatchScope::DispatchScope(EventManager* manager)
    : manager(manager)
{
    ++manager->m_dispatchDepth;
}

EventManager::DispatchScope::~DispatchScope()
{
    if(--manager->m_dispatchDepth == 0)
    {
        manager->FlushAndCompact();
    }
}

EventSubscription EventManager::SubscribeInternal(EventType type, Callback callback)
{
    auto&      bucket = m_eventBuckets[type];
    const auto id     = m_nextId++;
    if(m_dispatchDepth > 0)
        MarkDirty(type, bucket);
    auto& slots = m_dispatchDepth > 0 ? bucket.pending : bucket.handlers;
    slots.push_back({id, std::move(callback)});
    return EventSubscription(this, type, id);
}

void EventManager::Dispatch(const IEvent& event)
{
    auto it = m_eventBuckets.find(typeid(event));
    if(it == m_eventBuckets.end())
        return;

    // References to buckets survive rehash during a nested subscription.
    DispatchScope scope(this);
    for(auto& slot : it->second.handlers)
        if(slot.active)
            slot.callback(event);
}

void EventManager::Unsubscribe(EventType type, uint64_t id)
{
    auto it = m_eventBuckets.find(type);
    if(it == m_eventBuckets.end())
        return;
    auto& bucket = it->second;
    for(auto* slots : {&bucket.handlers, &bucket.pending})
    {
        auto slot = std::find_if(slots->begin(), slots->end(), [id](const auto& entry) { return entry.id == id; });
        if(slot == slots->end())
            continue;
        slot->active = false;
        MarkDirty(type, bucket);
        if(m_dispatchDepth == 0)
            FlushAndCompact();
        return;
    }
}

void EventManager::MarkDirty(EventType type, EventBucket& bucket)
{
    if(!bucket.dirty)
    {
        m_dirty.push_back(type);
        bucket.dirty = true;
    }
}

void EventManager::FlushAndCompact()
{
    // Destroy captures only after the buckets are stable, as destruction may unsubscribe.
    std::list<HandlerSlot> retired;
    for(auto type : m_dirty)
    {
        auto  it     = m_eventBuckets.find(type);
        auto& bucket = it->second;
        bucket.dirty = false;
        auto& slots  = bucket.handlers;
        slots.splice(slots.end(), bucket.pending);
        for(auto slot = slots.begin(); slot != slots.end();)
        {
            auto current = slot++;
            if(!current->active)
                retired.splice(retired.end(), slots, current);
        }
        if(slots.empty())
            m_eventBuckets.erase(it);
    }
    m_dirty.clear();
}

void EventManager::DispatchQueued()
{
    if(m_draining)
        return;
    m_draining = true;
    struct DrainScope
    {
        bool* draining;
        ~DrainScope() { *draining = false; }
    } scope{&m_draining};
    std::vector<std::unique_ptr<IEvent>> batch;
    batch.swap(m_queue);
    for(const auto& event : batch)
        Dispatch(*event);
}

void EventManager::ClearQueued()
{
    m_queue.clear();
}

}  // namespace spark::event
