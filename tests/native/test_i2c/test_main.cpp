#include "fixture.h"

using namespace codal;

FakeSensor sensor;

void setUp()
{
    emptyBus();
    sensor        = FakeSensor();
    fakeBus[0xEC] = &sensor;
}
void tearDown() {}

void writes_a_register()
{
    bus.beginTransmission(0xEC);
    bus.writeRegister(0x10, 0x42);
    TEST_ASSERT_EQUAL(I2C_OK, bus.endTransmission());
    TEST_ASSERT_EQUAL_HEX8(0x42, sensor.registers[0x10]);
}

void reads_registers()
{
    sensor.set(0x20, {1, 2, 3});
    auto data = bus.readRegister(0xEC, 0x20, 3);
    TEST_ASSERT_EQUAL(3, data.size());
    TEST_ASSERT_EQUAL(1, data[0]);
    TEST_ASSERT_EQUAL(3, data[2]);
}

// The sensor takes the first byte of a message as a register: a cut message writes elsewhere.
void sends_a_long_message_in_one_piece()
{
    uint8_t message[61];
    for (int i = 0; i < 61; i++) message[i] = i;
    message[0] = 0x40;

    bus.write(0xEC, message, 61);

    TEST_ASSERT_EQUAL(1, sensor.messages.size());
    for (int i = 1; i < 61; i++) TEST_ASSERT_EQUAL(i, sensor.registers[0x40 + i - 1]);
}

// The usual way to look for a sensor.
void an_empty_message_tells_if_the_sensor_is_there()
{
    bus.beginTransmission(0xEC);
    TEST_ASSERT_EQUAL(I2C_OK, bus.endTransmission());

    bus.beginTransmission(0x20);
    TEST_ASSERT_NOT_EQUAL(I2C_OK, bus.endTransmission());

    TEST_ASSERT_TRUE(bus.isDeviceAvailable(0xEC));
    TEST_ASSERT_FALSE(bus.isDeviceAvailable(0x20));
}

void reports_a_missing_sensor()
{
    bus.beginTransmission(0x20);
    bus.writeRegister(1, 2);
    TEST_ASSERT_NOT_EQUAL(I2C_OK, bus.endTransmission());
}

void reads_zeros_without_a_sensor()
{
    auto data = bus.readRegister(0x20, 0, 2);
    TEST_ASSERT_EQUAL(2, data.size());
    TEST_ASSERT_EQUAL(0, data[0]);
}

void the_result_tells_if_the_sensor_answered()
{
    uint8_t data[2] = {1, 2};
    TEST_ASSERT_EQUAL(DEVICE_OK, bus.write(0xEC, data, 2));
    TEST_ASSERT_EQUAL(DEVICE_OK, bus.read(0xEC, data, 2));

    TEST_ASSERT_EQUAL(DEVICE_I2C_ERROR, bus.write(0x20, data, 2));
    TEST_ASSERT_EQUAL(DEVICE_I2C_ERROR, bus.read(0x20, data, 2));
    TEST_ASSERT_EQUAL(0, data[0]);
    TEST_ASSERT_EQUAL(0, data[1]);
}

void refuses_to_end_what_was_not_begun()
{
    TEST_ASSERT_EQUAL(I2C_ERROR, bus.endTransmission());
}

void forgets_what_was_written_before_the_message()
{
    bus.write((uint8_t)9);
    bus.beginTransmission(0xEC);
    bus.writeRegister(0x10, 7);
    bus.endTransmission();
    TEST_ASSERT_EQUAL(2, sensor.messages[0].size());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(writes_a_register);
    RUN_TEST(reads_registers);
    RUN_TEST(sends_a_long_message_in_one_piece);
    RUN_TEST(an_empty_message_tells_if_the_sensor_is_there);
    RUN_TEST(reports_a_missing_sensor);
    RUN_TEST(reads_zeros_without_a_sensor);
    RUN_TEST(the_result_tells_if_the_sensor_answered);
    RUN_TEST(refuses_to_end_what_was_not_begun);
    RUN_TEST(forgets_what_was_written_before_the_message);
    return UNITY_END();
}
