#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "event_subscription.h"

namespace spark::event {

using TypeKey = const void*;

// Opt-out trait: give a specialization with std::false_type for events that
// borrow state (for example InputStateEvent) so they cannot be enqueued.
// Events stay plain structs with no members added for this purpose.
template <class T>
struct Enqueueable : std::true_type
{
};

namespace detail {

// Non-const inline variable template: one address per type across all
// translation units, and the linker cannot merge distinct addresses.
template <class T>
inline unsigned char typeToken{};

template <class T>
TypeKey TypeKeyOf() noexcept
{
    return &typeToken<std::remove_cvref_t<T>>;
}

template <class T, class F>
std::function<void(const void*)> MakeInvoke(F&& callback)
{
    return
        [fn = std::forward<F>(callback)](const void* event) { fn(*static_cast<const std::remove_cvref_t<T>*>(event)); };
}

struct HandlerSlot
{
    uint64_t                         id  = 0;
    TypeKey                          key = nullptr;
    std::function<void(const void*)> invoke;
    bool                             active = true;
};

struct PendingAdd
{
    TypeKey                      key = nullptr;
    std::unique_ptr<HandlerSlot> slot;
};

struct QueueNode
{
    virtual ~QueueNode()                     = default;
    virtual void DispatchTo(EventManager& m) = 0;
};

template <class T>
struct QueueNodeImpl final : QueueNode
{
    explicit QueueNodeImpl(T&& value)
        : event(std::move(value))
    {
    }

    void DispatchTo(EventManager& manager) override;

    T event;
};

}  // namespace detail

class EventManager
{
public:
    EventManager()                               = default;
    ~EventManager()                              = default;
    EventManager(const EventManager&)            = delete;
    EventManager& operator=(const EventManager&) = delete;
    EventManager(EventManager&&)                 = delete;
    EventManager& operator=(EventManager&&)      = delete;

    template <class T, class F>
    [[nodiscard]] EventSubscription Subscribe(F&& callback);

    template <class T>
    void Dispatch(const T& event);

    template <class T>
        requires Enqueueable<std::remove_cvref_t<T>>::value
    void Enqueue(T event);

    void DispatchQueued();
    void ClearQueued();

private:
    friend class EventSubscription;

    struct DispatchScope
    {
        explicit DispatchScope(EventManager& manager);
        ~DispatchScope();

        EventManager& manager;
    };

    void Unsubscribe(uint64_t id);
    void FlushAndCompact();

    std::vector<std::unique_ptr<detail::HandlerSlot>>  m_slots;
    std::vector<detail::PendingAdd>                    m_pendingAdds;
    std::unordered_map<uint64_t, detail::HandlerSlot*> m_slotById;
    std::deque<std::unique_ptr<detail::QueueNode>>     m_queue;

    uint64_t m_nextId        = 1;
    size_t   m_dispatchDepth = 0;
    bool     m_draining      = false;
};

template <class T, class F>
EventSubscription EventManager::Subscribe(F&& callback)
{
    using U = std::remove_cvref_t<T>;
    static_assert(std::is_invocable_v<std::decay_t<F>&, const U&>, "Event callback must be callable with const T&.");

    const TypeKey  key = detail::TypeKeyOf<U>();
    const uint64_t id  = m_nextId++;

    auto slot    = std::make_unique<detail::HandlerSlot>();
    slot->id     = id;
    slot->key    = key;
    slot->invoke = detail::MakeInvoke<U>(std::forward<F>(callback));

    detail::HandlerSlot* slotPtr = slot.get();
    m_slotById.emplace(id, slotPtr);

    if(m_dispatchDepth > 0)
    {
        m_pendingAdds.push_back(detail::PendingAdd{key, std::move(slot)});
    }
    else
    {
        m_slots.push_back(std::move(slot));
    }

    return EventSubscription(this, key, id);
}

template <class T>
void EventManager::Dispatch(const T& event)
{
    const TypeKey key = detail::TypeKeyOf<T>();
    if(m_slots.empty() && m_pendingAdds.empty())
    {
        return;
    }

    DispatchScope scope(*this);
    for(auto& slot : m_slots)
    {
        if(slot && slot->active && slot->key == key)
        {
            slot->invoke(&event);
        }
    }
}

template <class T>
    requires Enqueueable<std::remove_cvref_t<T>>::value
void EventManager::Enqueue(T event)
{
    using U = std::remove_cvref_t<T>;
    m_queue.push_back(std::make_unique<detail::QueueNodeImpl<U>>(std::move(event)));
}

namespace detail {

template <class T>
void QueueNodeImpl<T>::DispatchTo(EventManager& manager)
{
    manager.Dispatch(event);
}

}  // namespace detail

}  // namespace spark::event
