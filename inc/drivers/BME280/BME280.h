#pragma once

#include "STM32I2C.h"

namespace codal {

/**
 * Bosch BME280: temperature, relative humidity and pressure.
 *
 * It is the environment sensor of the STeaMi V1c, at the address 0x76 of the internal I2C bus.
 * The sensor measures by itself eight times a second (normal mode, no oversampling, no
 * filter): every getter reads the last measure.
 */
class BME280 {
  public:
    /**
     * @param i2c the bus of the sensor
     * @param address the address on 8 bits, as the other drivers take it: 0xEC for 0x76 (SDO
     *                to ground), 0xEE for 0x77
     */
    BME280(STM32I2C& i2c, uint16_t address = 0xEC) : i2c(i2c), address(address), ready(false), fine(0) {}

    /**
     * Resets the sensor, reads its calibration and starts the measures.
     *
     * @return true if a BME280 answered
     */
    bool init();

    /** @return the chip id: 0x60 for a BME280 */
    uint8_t whoAmI();

    /** @return the temperature in degrees Celsius, NAN without the sensor */
    float getTemperature();

    /** @return the relative humidity in percent, 0 to 100, NAN without the sensor */
    float getHumidity();

    /** @return the pressure in hectopascals, NAN without the sensor */
    float getPressure();

    /** Stops the measures (sleep mode). init() starts them again. */
    void off();

  private:
    struct Raw {
        int32_t pressure;
        int32_t temperature;
        int32_t humidity;
    };

    bool readRaw(Raw& raw);
    float compensateTemperature(int32_t raw);
    uint8_t getRegister(uint8_t reg);
    void setRegister(uint8_t reg, uint8_t value);

    STM32I2C& i2c;
    uint16_t address;
    bool ready;

    // calibration (dig_T1 to dig_H6 in the datasheet; the short names are pin macros)
    uint16_t digT1;
    int16_t digT2, digT3;
    uint16_t digP1;
    int16_t digP2, digP3, digP4, digP5, digP6, digP7, digP8, digP9;
    uint8_t digH1, digH3;
    int16_t digH2, digH4, digH5;
    int8_t digH6;

    // fine temperature of the last compensation: the pressure and the humidity depend on it
    float fine;
};

}  // namespace codal
