#include "fixture.h"
#include "lis2mdl.h"

using namespace codal;

FakeSensor sensor;
LIS2MDL lis(&bus);

void setUp()
{
    emptyBus();
    sensor                 = FakeSensor();
    fakeBus[0x3C]          = &sensor;
    sensor.registers[0x60] = 0x03;  // idle, as after a reset
}
void tearDown() {}

void measures_continuously_at_100_hz()
{
    lis.init();
    TEST_ASSERT_EQUAL_HEX8(0x0C, sensor.registers[0x60]);
    TEST_ASSERT_EQUAL_HEX8(0x10, sensor.registers[0x62]);
}

void changes_one_setting_at_a_time()
{
    lis.init();
    lis.setODR(LIS2_ODR::F_20_HZ);
    TEST_ASSERT_EQUAL_HEX8(0x04, sensor.registers[0x60]);
    lis.setLowPowerMode(true);
    TEST_ASSERT_EQUAL_HEX8(0x14, sensor.registers[0x60]);
    lis.setLowPassFilter(true);
    TEST_ASSERT_EQUAL_HEX8(0x01, sensor.registers[0x61]);
}

// 1.5 milligauss a unit
void gives_the_field_in_milligauss()
{
    sensor.set(0x68, {100, 0, 0x9C, 0xFF, 0, 0x80});
    Lis2Data data = lis.readData();
    TEST_ASSERT_EQUAL_FLOAT(150, data.x);
    TEST_ASSERT_EQUAL_FLOAT(-150, data.y);
    TEST_ASSERT_EQUAL_FLOAT(-49'152, data.z);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(measures_continuously_at_100_hz);
    RUN_TEST(changes_one_setting_at_a_time);
    RUN_TEST(gives_the_field_in_milligauss);
    return UNITY_END();
}
