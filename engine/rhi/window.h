#pragma once

#include <utils/event.h>

#include <cstdint>
#include <memory>

namespace spark::rhi {

class IWindow
{
public:
    virtual ~IWindow() = default;

    virtual void* GetNativeWindow() const = 0;

    virtual void GetSize(uint32_t& width, uint32_t& height) const = 0;

    virtual bool ShouldResize() const                           = 0;
    virtual void NotifySwapChainSize(uint32_t width, uint32_t height) = 0;

    virtual bool IsAlive() const = 0;

    virtual void PollEvents(IEventDispatcher& dispatcher) = 0;
};

using WindowHandle = std::shared_ptr<IWindow>;

class WindowCloseEvent : public IEvent
{
public:
    SPARK_EVENT_TYPE_DECL(WindowCloseEvent)

    WindowCloseEvent()
        : IEvent(StaticType)
    {
    }
};

class WindowResizedEvent : public IEvent
{
public:
    SPARK_EVENT_TYPE_DECL(WindowResizedEvent)

    WindowResizedEvent(uint32_t width_, uint32_t height_)
        : IEvent(StaticType), width(width_), height(height_)
    {
    }

    uint32_t width  = 0;
    uint32_t height = 0;
};

}  // namespace spark::rhi
