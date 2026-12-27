#pragma once

#include <stdint.h>

#include "FakePin.h"

namespace codal {
// The part of the I2C class of codal-core that STM32I2C redefines.
class I2C {
  public:
    I2C(STM32Pin&, STM32Pin&) {}
    virtual ~I2C() {}
    virtual int setFrequency(uint32_t) { return 0; }
    virtual int write(uint8_t) { return 0; }
    virtual int write(uint16_t, uint8_t*, int, bool = false) { return 0; }
    virtual int writeRegister(uint16_t, uint8_t, uint8_t) { return 0; }
    virtual int read(uint16_t, uint8_t*, int, bool = false) { return 0; }
    virtual int readRegister(uint16_t, uint8_t, uint8_t*, int, bool = true) { return 0; }
};
}  // namespace codal
