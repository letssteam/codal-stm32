#pragma once

// Stands for inc/STM32Pin.h, whose guard the Makefile defines.

#include "uart.h"

namespace codal {
struct Pin {
    PinNumber name = static_cast<PinNumber>(0);
};
struct STM32Pin : Pin {};
}  // namespace codal
