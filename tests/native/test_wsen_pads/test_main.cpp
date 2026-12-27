#include "WSEN-PADS.h"
#include "fixture.h"

using namespace codal;

FakeSensor sensor;
WSEN_PADS pads(bus);

void setUp()
{
    emptyBus();
    sensor        = FakeSensor();
    fakeBus[0xB8] = &sensor;
}
void tearDown() {}

void starts_at_50_hz()
{
    pads.init();
    TEST_ASSERT_EQUAL_HEX8(0b0100'1110, sensor.registers[0x10]);
    TEST_ASSERT_EQUAL_HEX8(0b0000'0010, sensor.registers[0x11]);
}

void stops_and_starts_at_the_same_rate()
{
    pads.init();
    pads.setODR(WSEN_PADS_ODR::RATE_10_HZ);
    pads.off();
    TEST_ASSERT_EQUAL_HEX8(0b0000'1110, sensor.registers[0x10]);
    pads.on();
    TEST_ASSERT_EQUAL_HEX8(0b0010'1110, sensor.registers[0x10]);
}

void a_new_sensor_stays_off_until_a_rate_is_chosen()
{
    alignas(WSEN_PADS) unsigned char memory[sizeof(WSEN_PADS)];
    memset(memory, 0x07, sizeof(memory));
    WSEN_PADS* fresh = new (memory) WSEN_PADS(bus);
    fresh->on();
    TEST_ASSERT_EQUAL_HEX8(0, sensor.registers[0x10]);
}

// 1013.25 hPa is 1013.25 * 4096
void gives_the_pressure_in_kilopascals()
{
    sensor.set(0x28, {0x00, 0x54, 0x3F});
    TEST_ASSERT_FLOAT_WITHIN(0.001, 101.325, pads.getPressure());
}

void gives_a_temperature_below_zero()
{
    sensor.set(0x2B, {0x06, 0xFF});
    TEST_ASSERT_FLOAT_WITHIN(0.001, -2.5, pads.getTemperature());
}

void starts_one_measure()
{
    pads.oneShotMeasure();
    TEST_ASSERT_EQUAL_HEX8(0x01, sensor.registers[0x11]);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(starts_at_50_hz);
    RUN_TEST(stops_and_starts_at_the_same_rate);
    RUN_TEST(a_new_sensor_stays_off_until_a_rate_is_chosen);
    RUN_TEST(gives_the_pressure_in_kilopascals);
    RUN_TEST(gives_a_temperature_below_zero);
    RUN_TEST(starts_one_measure);
    return UNITY_END();
}
