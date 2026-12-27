#pragma once

#include <stdint.h>

// The clock of the tests: it only moves when a test moves it.
inline uint32_t fakeMillis = 0;

inline uint32_t getCurrentMillis()
{
    return fakeMillis;
}
inline uint32_t getCurrentMicros()
{
    return fakeMillis * 1'000;
}
