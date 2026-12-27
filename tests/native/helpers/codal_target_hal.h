#pragma once

#include "clock.h"

inline void target_wait(uint32_t milliseconds)
{
    fakeMillis += milliseconds;
}
