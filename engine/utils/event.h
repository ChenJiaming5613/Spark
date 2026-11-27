#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace spark {

using EventType = uint64_t;

constexpr EventType CompileTimeHash(std::string_view name)
{
    EventType hash = 14695981039346656037ull;
    for(char c : name)
    {
        hash ^= static_cast<unsigned char>(c);
        hash *= 1099511628211ull;
    }
    return hash;
}

#define SPARK_EVENT_TYPE_DECL(Type)                                  \
    static constexpr EventType StaticType = CompileTimeHash(#Type); \
    EventType GetType() const override { return StaticType; }

class IEvent
{
public:
    virtual ~IEvent() = default;

    explicit IEvent(EventType type)
        : type(type)
    {
    }

    virtual EventType GetType() const { return type; }

    void     SetCookie(uint64_t value) { cookie = value; }
    uint64_t GetCookie() const         { return cookie; }

private:
    EventType type   = 0;
    uint64_t  cookie = 0;
};

class IEventHandler
{
public:
    virtual ~IEventHandler() = default;
};

class IEventDispatcher
{
public:
    virtual ~IEventDispatcher() = default;

    template <typename T, typename... Args>
    void Enqueue(Args&&... args)
    {
        EnqueueEvent(std::make_unique<T>(std::forward<Args>(args)...));
    }

    virtual void EnqueueEvent(std::unique_ptr<IEvent> event) = 0;
    virtual void Dispatch()                                  = 0;
};

class EventDispatcher final : public IEventDispatcher
{
public:
    template <typename T, typename Handler, bool (Handler::*Fn)(const T&)>
    void RegisterHandler(Handler* handler)
    {
        m_handlers[T::StaticType].push_back([handler](const IEvent& event) {
            return (handler->*Fn)(static_cast<const T&>(event));
        });
    }

    void EnqueueEvent(std::unique_ptr<IEvent> event) override;
    void Dispatch() override;

private:
    std::vector<std::unique_ptr<IEvent>> m_queue;
    std::unordered_map<EventType, std::vector<std::function<bool(const IEvent&)>>> m_handlers;
};

}  // namespace spark
