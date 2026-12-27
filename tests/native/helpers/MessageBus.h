#pragma once

#include <functional>

#include "Event.h"

namespace codal {
// The message bus of the tests: it keeps the last listener, and the test calls it.
class MessageBus {
  public:
    template <typename T>
    int listen(int id, int value, T* object, void (T::*handler)(Event))
    {
        listenedId    = id;
        listenedValue = value;
        fire          = [object, handler]() { (object->*handler)(Event()); };
        return 0;
    }

    int listenedId    = 0;
    int listenedValue = 0;
    std::function<void()> fire;

    static MessageBus* defaultEventBus;
};
inline MessageBus fakeMessageBus;
inline MessageBus* MessageBus::defaultEventBus = &fakeMessageBus;
}  // namespace codal
