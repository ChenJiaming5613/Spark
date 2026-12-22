#pragma once

#include <concepts>
#include <functional>
#include <list>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "event.h"
#include "event_subscription.h"

namespace spark::event {

// Main thread only. The manager must outlive its subscriptions.
class EventManager
{
public:
    EventManager()                               = default;
    EventManager(const EventManager&)            = delete;
    EventManager& operator=(const EventManager&) = delete;
    EventManager(EventManager&&)                 = delete;
    EventManager& operator=(EventManager&&)      = delete;

    template <class T, class F>
        requires std::derived_from<std::remove_cvref_t<T>, IEvent> && std::is_final_v<std::remove_cvref_t<T>>
    [[nodiscard]] EventSubscription Subscribe(F&& callback)
    {
        using U = std::remove_cvref_t<T>;
        return SubscribeInternal(typeid(U), [fn = std::forward<F>(callback)](const IEvent& event) mutable {
            std::invoke(fn, static_cast<const U&>(event));
        });
    }

    void Dispatch(const IEvent& event);

    template <class T>
        requires std::derived_from<std::remove_cvref_t<T>, IEvent> && std::is_final_v<std::remove_cvref_t<T>>
                 && Enqueueable<std::remove_cvref_t<T>>::value
    void Enqueue(T event)
    {
        m_queue.push_back(std::make_unique<std::remove_cvref_t<T>>(std::move(event)));
    }

    void DispatchQueued();
    void ClearQueued();

private:
    friend class EventSubscription;
    using EventType = std::type_index;
    using Callback  = std::function<void(const IEvent&)>;

    struct HandlerSlot
    {
        uint64_t id;
        Callback callback;
        bool     active = true;
    };

    struct EventBucket
    {
        std::list<HandlerSlot> handlers;
        std::list<HandlerSlot> pending;
        bool                   dirty = false;
    };

    struct DispatchScope
    {
        explicit DispatchScope(EventManager* manager);
        ~DispatchScope();
        EventManager* manager;
    };

    EventSubscription SubscribeInternal(EventType type, Callback callback);
    void              Unsubscribe(EventType type, uint64_t id);
    void              MarkDirty(EventType type, EventBucket& bucket);
    void              FlushAndCompact();

    std::unordered_map<EventType, EventBucket> m_eventBuckets;
    std::vector<EventType>                     m_dirty;
    std::vector<std::unique_ptr<IEvent>>       m_queue;
    uint64_t                                   m_nextId        = 1;
    size_t                                     m_dispatchDepth = 0;
    bool                                       m_draining      = false;
};

}  // namespace spark::event
