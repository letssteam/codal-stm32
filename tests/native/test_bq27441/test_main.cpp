#include "BQ27441.h"
#include "fixture.h"

using namespace codal;

// The gauge answers a control command at the address where it was written.
class Gauge : public FakeSensor {
  public:
    void onWrite(const std::vector<uint8_t>& bytes) override
    {
        FakeSensor::onWrite(bytes);
        if (bytes.size() != 3 || bytes[0] != 0) return;
        uint16_t command = bytes[1] | (bytes[2] << 8);
        commands.push_back(command);
        if (command == 0x0000) set(0, {0x80, 0x20});  // INITCOMP and SS
        if (command == 0x0001) set(0, {0x21, 0x04});
        if (command == 0x0002) set(0, {0x09, 0x01});
    }
    std::vector<uint16_t> commands;
};

Gauge sensor;
BQ27441 gauge(&bus);

void setUp()
{
    emptyBus();
    sensor        = Gauge();
    fakeBus[0xAA] = &sensor;
}
void tearDown() {}

void unseals_resets_and_seals()
{
    gauge.init();
    const uint16_t expected[] = {0x8000, 0x8000, 0x0041, 0x0020};
    TEST_ASSERT_EQUAL(4, sensor.commands.size());
    TEST_ASSERT_EQUAL_HEX16_ARRAY(expected, sensor.commands.data(), 4);
}

void identifies_the_gauge()
{
    TEST_ASSERT_EQUAL_HEX16(0x0421, gauge.device_type());
    TEST_ASSERT_EQUAL_HEX16(0x0109, gauge.firmware_version());
}

void reads_the_status()
{
    TEST_ASSERT_TRUE(gauge.is_init());
    TEST_ASSERT_EQUAL(1, gauge.read_control_status().SS);
    sensor.set(0x06, {0x09, 0x00});
    TEST_ASSERT_TRUE(gauge.is_battery_detected());
    TEST_ASSERT_TRUE(gauge.is_battery_discharges());
    sensor.set(0x06, {0x00, 0x01});
    TEST_ASSERT_FALSE(gauge.is_battery_detected());
    TEST_ASSERT_FALSE(gauge.is_battery_discharges());
}

void converts_the_measures()
{
    sensor.set(0x02, {0xA6, 0x0B});  // 298.2 K
    sensor.set(0x04, {0x74, 0x0E});  // 3700 mV
    sensor.set(0x10, {0x9C, 0xFF});  // -100 mA
    sensor.set(0x18, {0x8E, 0xFE});  // -370 mW
    sensor.set(0x1C, {87, 0});
    TEST_ASSERT_FLOAT_WITHIN(0.01, 25.05, gauge.get_temperature());
    TEST_ASSERT_FLOAT_WITHIN(0.0001, 3.7, gauge.get_voltage());
    TEST_ASSERT_FLOAT_WITHIN(0.0001, -0.1, gauge.get_average_current());
    TEST_ASSERT_FLOAT_WITHIN(0.0001, -0.37, gauge.get_average_power());
    TEST_ASSERT_EQUAL(87, gauge.state_of_charge());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(unseals_resets_and_seals);
    RUN_TEST(identifies_the_gauge);
    RUN_TEST(reads_the_status);
    RUN_TEST(converts_the_measures);
    return UNITY_END();
}
