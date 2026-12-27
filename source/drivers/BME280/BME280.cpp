#include "BME280.h"

#include <cmath>

#include "codal_target_hal.h"

using namespace codal;

namespace {

constexpr uint8_t CHIP_ID          = 0x60;

constexpr uint8_t REG_CALIB_TP     = 0x88;  // 26 bytes: digT1..digT3, digP1..digP9, reserved, digH1
constexpr uint8_t REG_CHIP_ID      = 0xD0;
constexpr uint8_t REG_RESET        = 0xE0;
constexpr uint8_t REG_CALIB_H      = 0xE1;  // 7 bytes: digH2..digH6
constexpr uint8_t REG_CTRL_HUM     = 0xF2;
constexpr uint8_t REG_STATUS       = 0xF3;
constexpr uint8_t REG_CTRL_MEAS    = 0xF4;
constexpr uint8_t REG_CONFIG       = 0xF5;
constexpr uint8_t REG_DATA         = 0xF7;  // pressure (3), temperature (3), humidity (2)

constexpr uint8_t RESET_COMMAND    = 0xB6;
constexpr uint8_t STATUS_IM_UPDATE = 0x01;  // the calibration is being copied

constexpr uint8_t OVERSAMPLING_X1  = 0x01;
constexpr uint8_t MODE_SLEEP       = 0x00;
constexpr uint8_t MODE_NORMAL      = 0x03;
constexpr uint8_t STANDBY_125_MS   = 0x02;

constexpr uint8_t CALIB_TP_SIZE    = 26;
constexpr uint8_t CALIB_H_SIZE     = 7;
constexpr uint8_t DATA_SIZE        = 8;

inline uint16_t u16(const std::vector<uint8_t>& b, size_t i)
{
    return (uint16_t)(b[i] | (b[i + 1] << 8));
}

inline int16_t s16(const std::vector<uint8_t>& b, size_t i)
{
    return (int16_t)u16(b, i);
}

}  // namespace

uint8_t BME280::getRegister(uint8_t reg)
{
    auto value = i2c.readRegister(address, reg, 1);
    return value.empty() ? 0 : value[0];
}

void BME280::setRegister(uint8_t reg, uint8_t value)
{
    i2c.beginTransmission(address);
    i2c.writeRegister(reg, value);
    i2c.endTransmission();
}

uint8_t BME280::whoAmI()
{
    return getRegister(REG_CHIP_ID);
}

bool BME280::init()
{
    ready = false;

    if (whoAmI() != CHIP_ID) return false;

    setRegister(REG_RESET, RESET_COMMAND);
    target_wait(10);
    // the sensor copies its calibration after a reset: 2 ms, 50 ms allowed here
    for (int i = 0; i < 50 && (getRegister(REG_STATUS) & STATUS_IM_UPDATE); i++) target_wait(1);

    auto tp = i2c.readRegister(address, REG_CALIB_TP, CALIB_TP_SIZE);
    auto h  = i2c.readRegister(address, REG_CALIB_H, CALIB_H_SIZE);
    if (tp.size() != CALIB_TP_SIZE || h.size() != CALIB_H_SIZE) return false;

    digT1 = u16(tp, 0);
    digT2 = s16(tp, 2);
    digT3 = s16(tp, 4);
    digP1 = u16(tp, 6);
    digP2 = s16(tp, 8);
    digP3 = s16(tp, 10);
    digP4 = s16(tp, 12);
    digP5 = s16(tp, 14);
    digP6 = s16(tp, 16);
    digP7 = s16(tp, 18);
    digP8 = s16(tp, 20);
    digP9 = s16(tp, 22);
    digH1 = tp[25];

    digH2 = s16(h, 0);
    digH3 = h[2];
    // digH4 and digH5 are 12 bits each, signed, and share the byte 4
    digH4 = (int16_t)(((int8_t)h[3] << 4) | (h[4] & 0x0F));
    digH5 = (int16_t)(((int8_t)h[5] << 4) | (h[4] >> 4));
    digH6 = (int8_t)h[6];

    // The humidity setting is taken into account by the write of CTRL_MEAS that follows it.
    setRegister(REG_CTRL_HUM, OVERSAMPLING_X1);
    setRegister(REG_CONFIG, STANDBY_125_MS << 5);
    setRegister(REG_CTRL_MEAS, (OVERSAMPLING_X1 << 5) | (OVERSAMPLING_X1 << 2) | MODE_NORMAL);

    // first measure: about 10 ms
    target_wait(20);

    ready = true;
    return true;
}

void BME280::off()
{
    setRegister(REG_CTRL_MEAS, (OVERSAMPLING_X1 << 5) | (OVERSAMPLING_X1 << 2) | MODE_SLEEP);
    ready = false;
}

bool BME280::readRaw(Raw& raw)
{
    if (!ready) return false;

    // one read: the sensor freezes the eight bytes of a same measure
    auto d = i2c.readRegister(address, REG_DATA, DATA_SIZE);
    if (d.size() != DATA_SIZE) return false;

    raw.pressure    = ((int32_t)d[0] << 12) | ((int32_t)d[1] << 4) | (d[2] >> 4);
    raw.temperature = ((int32_t)d[3] << 12) | ((int32_t)d[4] << 4) | (d[5] >> 4);
    raw.humidity    = ((int32_t)d[6] << 8) | d[7];
    return true;
}

// Formulas of the datasheet (section 8.1, floating point version).

float BME280::compensateTemperature(int32_t raw)
{
    const float a = ((float)raw / 16384.0f - (float)digT1 / 1024.0f) * (float)digT2;
    const float b = (float)raw / 131072.0f - (float)digT1 / 8192.0f;
    fine          = a + b * b * (float)digT3;
    return fine / 5120.0f;
}

float BME280::getTemperature()
{
    Raw raw;
    if (!readRaw(raw)) return NAN;
    return compensateTemperature(raw.temperature);
}

float BME280::getPressure()
{
    Raw raw;
    if (!readRaw(raw)) return NAN;
    compensateTemperature(raw.temperature);

    float var1 = fine / 2.0f - 64000.0f;
    float var2 = var1 * var1 * (float)digP6 / 32768.0f;
    var2       = var2 + var1 * (float)digP5 * 2.0f;
    var2       = var2 / 4.0f + (float)digP4 * 65536.0f;
    var1       = ((float)digP3 * var1 * var1 / 524288.0f + (float)digP2 * var1) / 524288.0f;
    var1       = (1.0f + var1 / 32768.0f) * (float)digP1;
    if (var1 == 0.0f) return NAN;

    float p = 1048576.0f - (float)raw.pressure;
    p       = (p - var2 / 4096.0f) * 6250.0f / var1;
    var1    = (float)digP9 * p * p / 2147483648.0f;
    var2    = p * (float)digP8 / 32768.0f;
    p       = p + (var1 + var2 + (float)digP7) / 16.0f;

    return p / 100.0f;  // Pa to hPa
}

float BME280::getHumidity()
{
    Raw raw;
    if (!readRaw(raw)) return NAN;
    compensateTemperature(raw.temperature);

    float h = fine - 76800.0f;
    h       = ((float)raw.humidity - ((float)digH4 * 64.0f + (float)digH5 / 16384.0f * h)) *
              ((float)digH2 / 65536.0f * (1.0f + (float)digH6 / 67108864.0f * h * (1.0f + (float)digH3 / 67108864.0f * h)));
    h       = h * (1.0f - (float)digH1 * h / 524288.0f);

    if (h > 100.0f) return 100.0f;
    if (h < 0.0f) return 0.0f;
    return h;
}
