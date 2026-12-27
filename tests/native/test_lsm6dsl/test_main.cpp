#include "LSM6DSL.h"
#include "fixture.h"

using namespace codal;

FakeSensor sensor;
LSM6DSL lsm(&bus, 0xD4);

void setUp()
{
    emptyBus();
    sensor        = FakeSensor();
    fakeBus[0xD4] = &sensor;
    lsm.init();
}
void tearDown() {}

void starts_both_sensors()
{
    TEST_ASSERT_EQUAL_HEX8(0x44, sensor.registers[0x12]);  // BDU and IF_INC
    TEST_ASSERT_NOT_EQUAL(0, sensor.registers[0x10] >> 4);
    TEST_ASSERT_NOT_EQUAL(0, sensor.registers[0x11] >> 4);
}

void gives_the_acceleration_in_g()
{
    sensor.set(0x28, {0x00, 0x40, 0x00, 0xC0, 0, 0});
    TEST_ASSERT_FLOAT_WITHIN(0.001, 0.999, lsm.getAccelerometerMeasure()[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.001, -0.999, lsm.getAccelerometerMeasure()[1]);
}

// Each sensor has its own scale.
void the_scale_of_the_accelerometer_does_not_change_the_gyroscope()
{
    sensor.set(0x22, {0xE8, 0x03, 0, 0, 0, 0});
    TEST_ASSERT_FLOAT_WITHIN(0.001, 8.75, lsm.getGyroscopeMeasure()[0]);
    lsm.setAccelerometerFullScale(LSM6DSL_ACC_GYRO_FS_XL_8g);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 8.75, lsm.getGyroscopeMeasure()[0]);
    lsm.setGyroscopeFullScale(LSM6DSL_ACC_GYRO_FS_G_1000dps);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 35, lsm.getGyroscopeMeasure()[0]);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(starts_both_sensors);
    RUN_TEST(gives_the_acceleration_in_g);
    RUN_TEST(the_scale_of_the_accelerometer_does_not_change_the_gyroscope);
    return UNITY_END();
}
