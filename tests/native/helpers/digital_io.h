#pragma once

#include "pinmap.h"
#include "twi.h"

// The lines of the bus as plain pins. STM32I2C only reads SDA and only writes SCL.

#define LOW  0
#define HIGH 1

#define STM_PIN_INPUT             0
#define STM_MODE_OUTPUT_OD        1
#define STM_MODE_ANALOG           2
#define LL_GPIO_PULL_NO           0
#define STM_PIN_DATA(mode, up, f) (mode)

inline void pin_function(PinName, int) {}

inline int digitalReadFast(PinName)
{
    if (lateReadings > 0) {
        lateReadings--;
        return LOW;
    }
    return pulsesToFreeSda > 0 ? LOW : HIGH;
}

inline void digitalWriteFast(PinName, uint32_t level)
{
    static uint32_t last = HIGH;
    if (last == LOW && level == HIGH) {
        pulsesSent++;
        if (pulsesToFreeSda > 0) pulsesToFreeSda--;
    }
    last = level;
}
