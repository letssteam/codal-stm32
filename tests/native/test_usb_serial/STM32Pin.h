#pragma once

// Stands for inc/STM32Pin.h, whose guard the Makefile defines.

#include <stdint.h>

#include "PinNumber.h"

constexpr int PIN_CAPABILITY_ALL = 0;

namespace codal {
struct Pin {};
struct STM32Pin : Pin {
    STM32Pin(int, PinNumber, int) {}
};
}  // namespace codal
