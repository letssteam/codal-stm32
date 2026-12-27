#include "BME280.h"
#include "fixture.h"

using namespace codal;

FakeSensor sensor;
BME280 bme(bus);

void put16(uint8_t reg, int value)
{
    sensor.set(reg, {(uint8_t)value, (uint8_t)(value >> 8)});
}

// Calibration and raw values of the example of the BMP280 datasheet (section 3.12): 25.08 degrees, 1006.53 hPa.
void setUp()
{
    emptyBus();
    sensor                  = FakeSensor();
    fakeBus[0xEC]           = &sensor;
    sensor.registers[0xD0]  = 0x60;
    const int calibration[] = {27'504, 26'435, -1'000, 36'477, -10'685, 3'024, 2'855, 140, -7, 15'500, -14'600, 6'000};
    for (int i = 0; i < 12; i++) put16(0x88 + 2 * i, calibration[i]);
    sensor.registers[0xA1] = 75;
    // digH2 = 370, digH3 = 0, digH4 = 313, digH5 = 50, digH6 = 30
    put16(0xE1, 370);
    sensor.set(0xE3, {0, 313 >> 4, (313 & 0x0F) | ((50 & 0x0F) << 4), 50 >> 4, 30});
    sensor.set(0xF7, {415'148 >> 12, (415'148 >> 4) & 0xFF, (415'148 & 0x0F) << 4,  //
                      519'888 >> 12, (519'888 >> 4) & 0xFF, (519'888 & 0x0F) << 4, 0x6D, 0x60});
}
void tearDown() {}

void starts_the_measures()
{
    TEST_ASSERT_TRUE(bme.init());
    TEST_ASSERT_EQUAL_HEX8(0xB6, sensor.registers[0xE0]);
    TEST_ASSERT_EQUAL_HEX8(0x01, sensor.registers[0xF2]);
    TEST_ASSERT_EQUAL_HEX8(0x27, sensor.registers[0xF4]);
    TEST_ASSERT_EQUAL_HEX8(0x40, sensor.registers[0xF5]);
}

void gives_the_values_of_the_datasheet()
{
    bme.init();
    TEST_ASSERT_FLOAT_WITHIN(0.01, 25.08, bme.getTemperature());
    TEST_ASSERT_FLOAT_WITHIN(0.05, 1006.53, bme.getPressure());
}

// Expected value computed apart, with the formula of the datasheet in double precision.
double expectedHumidity(double raw, double fine)
{
    double h = fine - 76800.0;
    h        = (raw - (313 * 64.0 + 50 / 16384.0 * h)) * (370 / 65536.0 * (1.0 + 30 / 67108864.0 * h));
    return h * (1.0 - 75 * h / 524288.0);
}

void gives_the_humidity()
{
    bme.init();
    TEST_ASSERT_FLOAT_WITHIN(0.05, expectedHumidity(0x6D60, 25.0825 * 5'120), bme.getHumidity());
    sensor.set(0xFD, {0xFF, 0xFF});
    TEST_ASSERT_EQUAL_FLOAT(100, bme.getHumidity());
    sensor.set(0xFD, {0, 0});
    TEST_ASSERT_EQUAL_FLOAT(0, bme.getHumidity());
}

void gives_no_value_without_the_sensor()
{
    fakeBus.clear();
    TEST_ASSERT_FALSE(bme.init());
    TEST_ASSERT_FLOAT_IS_NAN(bme.getTemperature());
    TEST_ASSERT_FLOAT_IS_NAN(bme.getHumidity());
    TEST_ASSERT_FLOAT_IS_NAN(bme.getPressure());
}

void gives_no_value_once_off()
{
    bme.init();
    bme.off();
    TEST_ASSERT_EQUAL_HEX8(0x24, sensor.registers[0xF4]);
    TEST_ASSERT_FLOAT_IS_NAN(bme.getTemperature());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(starts_the_measures);
    RUN_TEST(gives_the_values_of_the_datasheet);
    RUN_TEST(gives_the_humidity);
    RUN_TEST(gives_no_value_without_the_sensor);
    RUN_TEST(gives_no_value_once_off);
    return UNITY_END();
}
