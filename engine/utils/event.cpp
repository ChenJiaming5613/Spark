#include "event.h"

#include <utility>

namespace spark {

void EventDispatcher::EnqueueEvent(std::unique_ptr<IEvent> event)
{
    if(event)
    {
        m_queue.emplace_back(std::move(event));
    }
}

void EventDispatcher::Dispatch()
{
    std::vector<std::unique_ptr<IEvent>> events;
    events.swap(m_queue);

    for(const auto& event : events)
    {
        auto it = m_handlers.find(event->GetType());
        if(it == m_handlers.end())
        {
            continue;
        }

        for(const auto& handler : it->second)
        {
            if(handler(*event))
            {
                break;
            }
        }
    }
}

}  // namespace spark
