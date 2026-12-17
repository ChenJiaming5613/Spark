#pragma once

#include <type_traits>

namespace spark::event {

class IEvent
{
public:
    virtual ~IEvent() = default;
};

// Specialize to false for events that borrow storage valid only during Dispatch.
template <class T>
struct Enqueueable : std::true_type
{
};

}  // namespace spark::event
