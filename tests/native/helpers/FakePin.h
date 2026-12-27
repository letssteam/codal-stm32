#pragma once

// The pin of the tests: it remembers its last level. It stands for inc/STM32Pin.h, whose guard it takes.
#define CODAL_STM32_PIN_H

#include "clock.h"

constexpr int DEVICE_PIN_EVENT_ON_EDGE = 2;
constexpr int DEVICE_PIN_EVT_FALL      = 3;

namespace codal {
class STM32Pin {
  public:
    explicit STM32Pin(int id = 0) : id(id) {}
    int setDigitalValue(int value) { return level = value; }
    int eventOn(int type) { return eventType = type; }

    int id;
    int name      = 0;
    int level     = -1;
    int eventType = 0;
};
}  // namespace codal
