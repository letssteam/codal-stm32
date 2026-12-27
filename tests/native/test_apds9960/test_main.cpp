#include "APDS9960.h"
#include "fixture.h"

using namespace codal;

FakeSensor sensor;
APDS9960 apds(bus, 0x72);

void setUp()
{
    emptyBus();
    sensor        = FakeSensor();
    fakeBus[0x72] = &sensor;
}
void tearDown() {}

void starts_with_the_gain_4()
{
    apds.init();
    TEST_ASSERT_EQUAL_HEX8(0x01, sensor.registers[0x80]);
    TEST_ASSERT_EQUAL_HEX8(0x01, sensor.registers[0x8F] & 0x03);
}

// 37 cycles of 2.78 ms, as the Arduino and MicroPython drivers: with one cycle, a room reads 0.
void measures_long_enough_for_a_room()
{
    apds.init();
    TEST_ASSERT_EQUAL_HEX8(0xDB, sensor.registers[0x81]);
    TEST_ASSERT_EQUAL_HEX8(0x00, sensor.registers[0x82]);  // reserved
    TEST_ASSERT_EQUAL_HEX8(0xFF, sensor.registers[0x83]);  // no long wait
}

void the_gain_keeps_the_other_settings()
{
    sensor.registers[0x8F] = 0b1100'0101;
    apds.setGain(APDS9960Gain::GAIN_x64);
    TEST_ASSERT_EQUAL_HEX8(0b1100'0111, sensor.registers[0x8F]);
}

// The sensor gives clear, red, green, blue; the driver gives red, green, blue, clear.
void gives_red_green_blue_clear()
{
    sensor.registers[0x80] = 1;
    sensor.registers[0x93] = 1;
    sensor.set(0x94, {0x04, 0x40, 0x01, 0x10, 0x02, 0x20, 0x03, 0x30});

    auto colors = apds.getColors();

    TEST_ASSERT_EQUAL_HEX16(0x1001, colors[0]);
    TEST_ASSERT_EQUAL_HEX16(0x2002, colors[1]);
    TEST_ASSERT_EQUAL_HEX16(0x3003, colors[2]);
    TEST_ASSERT_EQUAL_HEX16(0x4004, colors[3]);
    TEST_ASSERT_EQUAL_HEX8(0x01, sensor.registers[0x80]);  // the light measure is stopped
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(starts_with_the_gain_4);
    RUN_TEST(measures_long_enough_for_a_room);
    RUN_TEST(the_gain_keeps_the_other_settings);
    RUN_TEST(gives_red_green_blue_clear);
    return UNITY_END();
}
