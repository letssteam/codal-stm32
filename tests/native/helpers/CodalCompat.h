#pragma once

#include <stdint.h>

namespace codal {
// Always the same value, chosen by the test.
inline int fakeRandom = 0;

inline void seed_random(uint32_t) {}
inline int random(int max)
{
    return fakeRandom % max;
}
}  // namespace codal
