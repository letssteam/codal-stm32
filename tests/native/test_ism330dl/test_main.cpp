#include "fixture.h"
#include "ism330dl.h"

using namespace codal;

// The reset bit gives the registers their first values, then goes back to 0 by itself.
class Ism330dlSensor : public FakeSensor {
  public:
    void onWrite(const std::vector<uint8_t>& bytes) override
    {
        FakeSensor::onWrite(bytes);
        if (registers[0x12] & 1) {
            registers.fill(0);
            registers[0x12] = 0x04;
        }
    }
};

Ism330dlSensor sensor;
ISM330DL ism(&bus);

void setUp()
{
    emptyBus();
    sensor                 = Ism330dlSensor();
    fakeBus[0xD6]          = &sensor;
    sensor.registers[0x12] = 0x04;  // as after a reset
    ism                    = ISM330DL(&bus);
}
void tearDown() {}

// Without it, the two halves of a value may come from two measures.
void keeps_a_measure_until_it_is_read()
{
    ism.init();
    TEST_ASSERT_EQUAL_HEX8(0x44, sensor.registers[0x12]);
}

// The sensor stays powered when the processor restarts: it keeps the settings of the previous program.
void forgets_the_settings_of_the_previous_program()
{
    sensor.registers[0x10] = 0x8C;  // 8 g
    sensor.registers[0x11] = 0x8C;  // 2000 dps
    sensor.registers[0x15] = 0x10;
    ism.init();
    ism.setAccelerometerODR(ISM_ODR::F_104_HZ);
    ism.setGyroscopeODR(ISM_ODR::F_104_HZ);
    TEST_ASSERT_EQUAL_HEX8(0x40, sensor.registers[0x10]);
    TEST_ASSERT_EQUAL_HEX8(0x40, sensor.registers[0x11]);
    TEST_ASSERT_EQUAL_HEX8(0x00, sensor.registers[0x15]);
}

void init_brings_back_the_first_scales()
{
    ism.setAccelerometerFullScale(ISM_XL_FS::FS_8_G);
    ism.setGyroscopeFullScale(ISM_G_FS::FS_2000_DPS);
    ism.init();
    sensor.set(0x22, {0xE8, 0x03, 0, 0, 0, 0, 0x00, 0x40});
    TEST_ASSERT_FLOAT_WITHIN(0.001, 8.75, ism.readGyroscopeData().x);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 1, ism.readAccelerometerData().x);
}

void init_ends_without_the_sensor()
{
    emptyBus();
    ism.init();
}

// The sensor is in high performance mode when the bit is 0.
void high_performance_is_the_default()
{
    ism.setGyroscopeODR(ISM_ODR::F_104_HZ);
    ism.setAccelerometerODR(ISM_ODR::F_52_HZ);
    TEST_ASSERT_EQUAL_HEX8(0x40, sensor.registers[0x11]);
    TEST_ASSERT_EQUAL_HEX8(0x00, sensor.registers[0x16]);
    TEST_ASSERT_EQUAL_HEX8(0x30, sensor.registers[0x10]);
    TEST_ASSERT_EQUAL_HEX8(0x00, sensor.registers[0x15]);
}

void saves_power_when_asked()
{
    ism.setGyroscopeODR(ISM_ODR::F_104_HZ, false);
    ism.setAccelerometerODR(ISM_ODR::F_52_HZ, false);
    TEST_ASSERT_EQUAL_HEX8(0x80, sensor.registers[0x16]);
    TEST_ASSERT_EQUAL_HEX8(0x10, sensor.registers[0x15]);
}

void the_scale_and_the_rate_do_not_disturb_each_other()
{
    ism.setAccelerometerFullScale(ISM_XL_FS::FS_16_G);
    ism.setAccelerometerODR(ISM_ODR::F_104_HZ);
    TEST_ASSERT_EQUAL_HEX8(0x44, sensor.registers[0x10]);
    ism.setGyroscopeODR(ISM_ODR::F_104_HZ);
    ism.setGyroscopeFullScale(ISM_G_FS::FS_2000_DPS);
    TEST_ASSERT_EQUAL_HEX8(0x4C, sensor.registers[0x11]);
}

void gives_the_acceleration_in_g()
{
    sensor.set(0x28, {0x00, 0x40, 0x00, 0xC0, 0, 0});
    ISM_Data data = ism.readAccelerometerData();
    TEST_ASSERT_FLOAT_WITHIN(0.001, 1, data.x);
    TEST_ASSERT_FLOAT_WITHIN(0.001, -1, data.y);
    ism.setAccelerometerFullScale(ISM_XL_FS::FS_8_G);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 4, ism.readAccelerometerData().x);
}

// Datasheet: 8.75, 17.5, 35 and 70 thousandths of a degree per second a unit.
void gives_the_rotation_in_degrees_per_second()
{
    sensor.set(0x22, {0xE8, 0x03, 0x18, 0xFC, 0, 0});  // 1000, -1000
    ISM_Data data = ism.readGyroscopeData();
    TEST_ASSERT_FLOAT_WITHIN(0.001, 8.75, data.x);
    TEST_ASSERT_FLOAT_WITHIN(0.001, -8.75, data.y);
    ism.setGyroscopeFullScale(ISM_G_FS::FS_500_DPS);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 17.5, ism.readGyroscopeData().x);
    ism.setGyroscopeFullScale(ISM_G_FS::FS_1000_DPS);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 35, ism.readGyroscopeData().x);
    ism.setGyroscopeFullScale(ISM_G_FS::FS_2000_DPS);
    TEST_ASSERT_FLOAT_WITHIN(0.001, 70, ism.readGyroscopeData().x);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(keeps_a_measure_until_it_is_read);
    RUN_TEST(forgets_the_settings_of_the_previous_program);
    RUN_TEST(init_brings_back_the_first_scales);
    RUN_TEST(init_ends_without_the_sensor);
    RUN_TEST(high_performance_is_the_default);
    RUN_TEST(saves_power_when_asked);
    RUN_TEST(the_scale_and_the_rate_do_not_disturb_each_other);
    RUN_TEST(gives_the_acceleration_in_g);
    RUN_TEST(gives_the_rotation_in_degrees_per_second);
    return UNITY_END();
}
