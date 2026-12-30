#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

// The I2C peripheral of the tests. STM32I2C is the real one: only the layer under it is fake.

#define I2C_TXRX_BUFFER_SIZE 32

typedef enum {
    I2C_OK = 0,
    I2C_DATA_TOO_LONG,
    I2C_NACK_ADDR,
    I2C_NACK_DATA,
    I2C_ERROR,
    I2C_TIMEOUT,
    I2C_BUSY
} i2c_status_e;

struct i2c_t {
    int sda;
    int scl;
    int isMaster;
    int generalCall;
    int NoStretchMode;
};

/** A sensor made of 256 registers: the first byte written is a register, the next ones go in it and after. */
class FakeSensor {
  public:
    virtual ~FakeSensor() {}

    virtual void onWrite(const std::vector<uint8_t>& bytes)
    {
        messages.push_back(bytes);
        if (bytes.empty()) return;
        current = bytes[0];
        for (size_t i = 1; i < bytes.size(); i++) registers[current++] = bytes[i];
    }

    virtual uint8_t onRead() { return registers[current++]; }

    /** Puts bytes in the registers, from the first one. */
    void set(uint8_t first, const std::vector<uint8_t>& bytes)
    {
        for (uint8_t byte : bytes) registers[first++] = byte;
    }

    std::array<uint8_t, 256> registers{};
    std::vector<std::vector<uint8_t>> messages;  // everything the driver wrote
    uint8_t current = 0;
};

// The sensors on the bus, by address on 8 bits.
inline std::map<int, FakeSensor*> fakeBus;

inline uint32_t busFrequency = 0;  // the one of the last transfer

// A sensor cut in the middle of a byte holds SDA low, until it has seen this many pulses of SCL.
inline int pulsesToFreeSda = 0;
inline int pulsesSent      = 0;

// SDA goes back up late: this many readings still find it low.
inline int lateReadings = 0;

inline void i2c_init(i2c_t*, uint32_t frequency, uint32_t)
{
    busFrequency = frequency;
}
inline void i2c_deinit(i2c_t*) {}

inline i2c_status_e i2c_IsDeviceReady(i2c_t*, uint8_t address, uint32_t)
{
    if (pulsesToFreeSda > 0) return I2C_BUSY;
    return fakeBus.count(address) ? I2C_OK : I2C_NACK_ADDR;
}

// Each call starts with the address, as on the board: the sensor sees a new message.
inline i2c_status_e i2c_master_write(i2c_t* i2c, uint8_t address, uint8_t* data, uint16_t size)
{
    if (pulsesToFreeSda > 0) return I2C_BUSY;
    if (size == 0) return i2c_IsDeviceReady(i2c, address, 1);
    if (!fakeBus.count(address)) return I2C_NACK_DATA;
    fakeBus[address]->onWrite(std::vector<uint8_t>(data, data + size));
    return I2C_OK;
}

inline i2c_status_e i2c_master_read(i2c_t*, uint8_t address, uint8_t* data, uint16_t size)
{
    if (pulsesToFreeSda > 0) return I2C_BUSY;
    if (!fakeBus.count(address)) return I2C_NACK_DATA;
    for (uint16_t i = 0; i < size; i++) data[i] = fakeBus[address]->onRead();
    return I2C_OK;
}
