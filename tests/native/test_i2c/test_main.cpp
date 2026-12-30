#include "fixture.h"

using namespace codal;

FakeSensor sensor;

void setUp()
{
    emptyBus();
    pulsesToFreeSda = 0;
    lateReadings    = 0;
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

// A transfer cut in the middle of a byte: the sensor holds SDA low, and no transfer can start.
static void expectTheNextTransferWorks()
{
    uint8_t data[2] = {0x10, 7};
    TEST_ASSERT_EQUAL(DEVICE_OK, bus.write(0xEC, data, 2));
    TEST_ASSERT_EQUAL(7, sensor.registers[0x10]);
}

void a_failed_write_frees_the_bus()
{
    uint8_t data[2] = {1, 2};
    pulsesToFreeSda = 9;
    TEST_ASSERT_EQUAL(DEVICE_I2C_ERROR, bus.write(0xEC, data, 2));
    expectTheNextTransferWorks();
}

void a_failed_read_frees_the_bus()
{
    uint8_t data[2] = {1, 2};
    pulsesToFreeSda = 9;
    TEST_ASSERT_EQUAL(DEVICE_I2C_ERROR, bus.read(0xEC, data, 2));
    expectTheNextTransferWorks();
}

void a_failed_read_of_a_vector_frees_the_bus()
{
    pulsesToFreeSda = 9;
    bus.read(0xEC, (size_t)2);
    expectTheNextTransferWorks();
}

void looking_for_a_sensor_frees_the_bus()
{
    pulsesToFreeSda = 9;
    TEST_ASSERT_FALSE(bus.isDeviceAvailable(0xEC));
    expectTheNextTransferWorks();
}

void a_missing_sensor_sends_no_pulse()
{
    uint8_t data[2] = {1, 2};
    pulsesSent = 0;
    bus.write(0x20, data, 2);
    bus.read(0x20, data, 2);
    bus.isDeviceAvailable(0x20);
    TEST_ASSERT_EQUAL(0, pulsesSent);
}

void sda_low_for_a_moment_sends_no_pulse()
{
    uint8_t data[2] = {1, 2};
    pulsesSent   = 0;
    lateReadings = 5;
    bus.write(0x20, data, 2);
    TEST_ASSERT_EQUAL(0, pulsesSent);
}

// Runs every kind of transfer, and checks the frequency of each.
static void expectFrequency(codal::STM32I2C& i2c, uint32_t expected)
{
    uint8_t data[2] = {1, 2};

    busFrequency    = 0;
    i2c.write(0xEC, data, 2);
    TEST_ASSERT_EQUAL(expected, busFrequency);

    busFrequency = 0;
    i2c.read(0xEC, data, 2);
    TEST_ASSERT_EQUAL(expected, busFrequency);

    busFrequency = 0;
    i2c.read(0xEC, (size_t)2);
    TEST_ASSERT_EQUAL(expected, busFrequency);

    busFrequency = 0;
    i2c.isDeviceAvailable(0xEC);
    TEST_ASSERT_EQUAL(expected, busFrequency);
}

void every_transfer_uses_the_frequency()
{
    STM32I2C i2c(sda, scl);
    expectFrequency(i2c, 100'000);

    TEST_ASSERT_EQUAL(DEVICE_OK, i2c.setFrequency(400'000));
    expectFrequency(i2c, 400'000);
}

// The peripheral knows three speeds only.
void never_goes_faster_than_asked()
{
    STM32I2C i2c(sda, scl);
    const uint32_t cases[][2] = {{100'000, 100'000}, {399'999, 100'000},     {400'000, 400'000},
                                 {999'999, 400'000}, {1'000'000, 1'000'000}, {3'400'000, 1'000'000}};
    for (auto& c : cases) {
        TEST_ASSERT_EQUAL(DEVICE_OK, i2c.setFrequency(c[0]));
        expectFrequency(i2c, c[1]);
    }
}

void refuses_a_frequency_that_is_too_low()
{
    STM32I2C i2c(sda, scl);
    i2c.setFrequency(400'000);
    TEST_ASSERT_EQUAL(DEVICE_INVALID_PARAMETER, i2c.setFrequency(99'999));
    TEST_ASSERT_EQUAL(DEVICE_INVALID_PARAMETER, i2c.setFrequency(0));
    expectFrequency(i2c, 400'000);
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
    RUN_TEST(every_transfer_uses_the_frequency);
    RUN_TEST(never_goes_faster_than_asked);
    RUN_TEST(refuses_a_frequency_that_is_too_low);
    RUN_TEST(a_failed_write_frees_the_bus);
    RUN_TEST(a_failed_read_frees_the_bus);
    RUN_TEST(a_failed_read_of_a_vector_frees_the_bus);
    RUN_TEST(looking_for_a_sensor_frees_the_bus);
    RUN_TEST(a_missing_sensor_sends_no_pulse);
    RUN_TEST(sda_low_for_a_moment_sends_no_pulse);
    return UNITY_END();
}
