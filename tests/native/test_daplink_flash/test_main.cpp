#include <string>

#include "daplink_flash.h"
#include "fixture.h"

using namespace codal;

class Bridge : public FakeSensor {
  public:
    void onWrite(const std::vector<uint8_t>& bytes) override
    {
        FakeSensor::onWrite(bytes);
        if (bytes[0] == 0x11) {
            TEST_ASSERT_EQUAL(32, bytes.size());  // the bridge waits for exactly 30 bytes of data
            file.append(bytes.begin() + 2, bytes.begin() + 2 + bytes[1]);
        }
    }
    uint8_t onRead() override
    {
        fakeMillis += 1;
        return FakeSensor::onRead();
    }
    std::string file;
};

Bridge bridge;
DaplinkFlash flash(bus);

void setUp()
{
    emptyBus();
    bridge        = Bridge();
    fakeBus[0x76] = &bridge;
}
void tearDown() {}

const char* written(float value, uint8_t precision)
{
    bridge.file.clear();
    uint16_t count = flash.writeFloat(value, precision);
    TEST_ASSERT_EQUAL(bridge.file.size(), count);
    return bridge.file.c_str();
}

void pads_and_cuts_the_filename()
{
    TEST_ASSERT_TRUE(flash.setFilename("LOG", "CSV"));
    TEST_ASSERT_EQUAL_STRING_LEN("LOG     CSV", (char*)&bridge.messages.back()[1], 11);
    TEST_ASSERT_TRUE(flash.setFilename("VERYLONGNAME", "TEXT"));
    TEST_ASSERT_EQUAL_STRING_LEN("VERYLONGTEX", (char*)&bridge.messages.back()[1], 11);
    TEST_ASSERT_EQUAL(12, bridge.messages.back().size());
    TEST_ASSERT_FALSE(flash.setFilename("", "CSV"));
}

void writes_a_long_text_in_several_blocks()
{
    std::string text(70, 'a');
    text += "end";
    TEST_ASSERT_EQUAL(73, flash.writeString(text.c_str()));
    TEST_ASSERT_EQUAL_STRING(text.c_str(), bridge.file.c_str());
}

void writes_whole_numbers()
{
    flash.writeNumber(4'294'967'295u);
    TEST_ASSERT_EQUAL_STRING("4294967295", bridge.file.c_str());
}

void writes_decimals()
{
    TEST_ASSERT_EQUAL_STRING("21,5", written(21.5f, 1));
    TEST_ASSERT_EQUAL_STRING("3", written(3.2f, 0));
}

void keeps_the_zeros_after_the_comma()
{
    TEST_ASSERT_EQUAL_STRING("1,05", written(1.05f, 2));
    TEST_ASSERT_EQUAL_STRING("2,00", written(2, 2));
    TEST_ASSERT_EQUAL_STRING("0,007", written(0.007f, 3));
}

void writes_negative_numbers()
{
    TEST_ASSERT_EQUAL_STRING("-1,5", written(-1.5f, 1));
    TEST_ASSERT_EQUAL_STRING("-0,25", written(-0.25f, 2));
    TEST_ASSERT_EQUAL_STRING("0,0", written(-0.01f, 1));
}

void rounds_to_the_nearest()
{
    TEST_ASSERT_EQUAL_STRING("21,7", written(21.66f, 1));
    TEST_ASSERT_EQUAL_STRING("10,00", written(9.999f, 2));
}

void writes_nothing_for_what_it_cannot_write()
{
    TEST_ASSERT_EQUAL_STRING("", written(NAN, 2));
    TEST_ASSERT_EQUAL_STRING("", written(INFINITY, 2));
    TEST_ASSERT_EQUAL_STRING("", written(1e20f, 2));
}

void a_large_precision_is_limited()
{
    TEST_ASSERT_EQUAL_STRING("0,500000000", written(0.5f, 40));
}

void gives_up_when_the_bridge_stays_busy()
{
    bridge.registers[0x80] = 0x80;
    TEST_ASSERT_EQUAL(0, flash.writeString("a"));
    TEST_ASSERT_FALSE(flash.setFilename("A", "B"));
    TEST_ASSERT_EQUAL_STRING("", bridge.file.c_str());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(pads_and_cuts_the_filename);
    RUN_TEST(writes_a_long_text_in_several_blocks);
    RUN_TEST(writes_whole_numbers);
    RUN_TEST(writes_decimals);
    RUN_TEST(keeps_the_zeros_after_the_comma);
    RUN_TEST(writes_negative_numbers);
    RUN_TEST(rounds_to_the_nearest);
    RUN_TEST(writes_nothing_for_what_it_cannot_write);
    RUN_TEST(a_large_precision_is_limited);
    RUN_TEST(gives_up_when_the_bridge_stays_busy);
    return UNITY_END();
}
