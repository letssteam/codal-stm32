#include "HTS221.h"
#include "fixture.h"

using namespace codal;

FakeSensor sensor;
HTS221 hts(&bus, 0xBE);

// Calibration: 20.5 and 40.75 degrees for 0 and 1000, 30.5 and 70 % for -1000 and 1000.
void setUp()
{
    emptyBus();
    sensor        = FakeSensor();
    fakeBus[0xBE] = &sensor;
    sensor.set(0x30, {61, 140, 164, 326 & 0xFF});
    sensor.registers[0x35] = (326 >> 8) << 2;
    sensor.set(0x36, {0x18, 0xFC});
    sensor.set(0x3A, {0xE8, 0x03});
    sensor.set(0x3C, {0, 0, 0xE8, 0x03});
    hts.init();
}
void tearDown() {}

void temperature(int16_t raw)
{
    sensor.set(0x2A, {(uint8_t)raw, (uint8_t)(raw >> 8)});
}
void humidity(int16_t raw)
{
    sensor.set(0x28, {(uint8_t)raw, (uint8_t)(raw >> 8)});
}

void powers_on()
{
    TEST_ASSERT_EQUAL_HEX8(0x80, sensor.registers[0x20]);
    hts.powerOff();
    TEST_ASSERT_EQUAL_HEX8(0x00, sensor.registers[0x20]);
}

// The calibration is in eighths of a degree and halves of a percent.
void keeps_the_decimals_of_the_calibration()
{
    temperature(0);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 20.5, hts.getTemperature());
    temperature(1'000);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 40.75, hts.getTemperature());
    humidity(-1'000);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 30.5, hts.getHumidity());
}

void measures_between_and_around_the_two_points()
{
    temperature(500);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 30.625, hts.getTemperature());
    temperature(-1'000);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 0.25, hts.getTemperature());
    humidity(0);
    TEST_ASSERT_FLOAT_WITHIN(0.01, 50.25, hts.getHumidity());
}

void the_rate_keeps_the_power_bit()
{
    hts.setOutputRate(RATE_12HZ);
    TEST_ASSERT_EQUAL_HEX8(0x83, sensor.registers[0x20]);
}

void tells_which_data_is_ready()
{
    sensor.registers[0x27] = 0x02;
    TEST_ASSERT_TRUE(hts.isHumidityDataAvailable());
    TEST_ASSERT_FALSE(hts.isTemperatureDataAvailable());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(powers_on);
    RUN_TEST(keeps_the_decimals_of_the_calibration);
    RUN_TEST(measures_between_and_around_the_two_points);
    RUN_TEST(the_rate_keeps_the_power_bit);
    RUN_TEST(tells_which_data_is_ready);
    return UNITY_END();
}
