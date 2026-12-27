#pragma once

#include <unity.h>

#include "STM32I2C.h"

// What each suite of a driver starts with: an empty bus.
inline codal::STM32Pin sda, scl;
inline codal::STM32I2C bus(sda, scl);

inline void emptyBus()
{
    fakeBus.clear();
    fakeMillis = 0;
}
