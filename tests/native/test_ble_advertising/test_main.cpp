#include <unity.h>

#include "AdvertisingData.h"
#include "BLERemoteDevice.h"

void setUp() {}
void tearDown() {}

// The parameters of an LE Advertising Report event, as the radio gives them.
static std::vector<uint8_t> report(const std::vector<uint8_t>& data, uint8_t rssi = 0xC4)
{
    std::vector<uint8_t> event = {0x02, 1, 0, 1, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, (uint8_t)data.size()};
    event.insert(event.end(), data.begin(), data.end());
    event.push_back(rssi);
    return event;
}

static void test_reads_a_report()
{
    auto event = report({2, 0x01, 0x06, 4, 0x09, 'a', 'b', 'c', 5, 0x16, 0x1C, 0x18, 7, 8});
    BLEAdvertisingReport r(event);

    TEST_ASSERT_EQUAL_INT8(-60, r.rssi);
    TEST_ASSERT_EQUAL_HEX32(0x6655, r.address.getMSBAddress());
    TEST_ASSERT_EQUAL_HEX32(0x44332211, r.address.getLSBAddress());
    TEST_ASSERT_EQUAL_HEX8(0x06, r.flags);
    TEST_ASSERT_EQUAL_STRING("abc", r.name.c_str());
    TEST_ASSERT_EQUAL_size_t(1, r.serviceData.size());
    TEST_ASSERT_EQUAL_HEX16(0x181C, r.serviceData[0].uuid);
    TEST_ASSERT_EQUAL_size_t(2, r.serviceData[0].data.size());
    TEST_ASSERT_EQUAL_UINT8(8, r.serviceData[0].data[1]);
}

static void test_hides_the_characters_that_do_not_print()
{
    auto event = report({4, 0x09, 'a', 0x07, 0xE9});
    TEST_ASSERT_EQUAL_STRING("a??", BLEAdvertisingReport(event).name.c_str());
}

// Any device nearby can send these: they must neither crash nor block the board.
static void test_survives_malformed_data()
{
    const std::vector<std::vector<uint8_t>> all = {
        {},                    // nothing
        {0},                   // empty structure
        {0, 0x09},             // empty structure, then what looks like a name
        {0, 0x16, 0, 0},       // same with service data
        {1, 0x01},             // flags without value
        {1, 0x09},             // empty name
        {1, 0x16},             // service data without UUID
        {2, 0x16, 0x1C},       // half a UUID
        {30, 0x09, 'a'},       // name longer than the report
        {255, 0x16, 1, 2, 3},  // service data longer than the report
        {2, 0x01},             // cut in the middle
    };
    for (auto data : all) {
        auto event = report(data);
        BLEAdvertisingReport r(event);
        TEST_ASSERT_EQUAL_STRING("", r.name.c_str());
        TEST_ASSERT_EQUAL_size_t(0, r.serviceData.size());
        TEST_ASSERT_EQUAL_INT8(-60, r.rssi);
    }
}

static void test_survives_an_event_cut_anywhere()
{
    const auto whole = report({4, 0x09, 'a', 'b', 'c', 5, 0x16, 0x1C, 0x18, 7, 8});
    for (size_t size = 0; size < whole.size(); size++) {
        // a buffer of the exact size, so that AddressSanitizer sees the first byte too many
        std::vector<uint8_t> event(whole.begin(), whole.begin() + size);
        event.shrink_to_fit();
        BLEAdvertisingReport r(event);
        TEST_ASSERT_LESS_OR_EQUAL(3, r.name.size());
    }
}

static void test_reads_the_longest_report()
{
    std::vector<uint8_t> data(250, 0x55);
    data[0]    = 249;
    auto event = report(data);
    TEST_ASSERT_EQUAL_INT8(-60, BLEAdvertisingReport(event).rssi);
}

static void test_merges_the_reports_of_a_device()
{
    auto first  = report({5, 0x16, 1, 0, 7, 8}, 0xC4);
    auto second = report({3, 0x09, 'h', 'i'}, 0xD8);
    auto devices =
        BLERemoteDevice::buildFromAdvertisingReports({BLEAdvertisingReport(first), BLEAdvertisingReport(second)});

    TEST_ASSERT_EQUAL_size_t(1, devices.size());
    TEST_ASSERT_EQUAL_STRING("hi", devices[0].getName().c_str());
    TEST_ASSERT_EQUAL_INT8(-40, devices[0].getRSSI());
    TEST_ASSERT_EQUAL_size_t(1, devices[0].getAllServiceDatas().size());
}

static void test_writes_the_advertising_data()
{
    AdvertisingData data;
    data.setFlags(0x06);
    data.setLocalName("STeaMi");
    data.setUserData("42");
    const uint8_t expected[] = {2, 0x01, 0x06, 7, 0x09, 'S', 'T', 'e', 'a', 'M', 'i', 5, 0x16, 0x1C, 0x18, '4', '2'};
    auto result              = data.toData();
    TEST_ASSERT_EQUAL_UINT8(sizeof(expected), data.getSignificantSize());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, result.data(), sizeof(expected));
}

// Whatever does not fit is cut, and the lengths say what is really there.
static void test_the_lengths_match_what_is_sent()
{
    for (size_t name = 0; name < 40; name++) {
        for (size_t user = 0; user < 40; user++) {
            AdvertisingData data;
            data.setFlags(0x06);
            data.setLocalName(std::string(name, 'n'));
            data.setUserData(std::string(user, 'u'));
            auto result  = data.toData();
            uint8_t size = data.getSignificantSize();
            TEST_ASSERT_LESS_OR_EQUAL(31, size);

            uint8_t index = 0;
            while (index < size) index += result[index] + 1;
            TEST_ASSERT_EQUAL_UINT8(size, index);
        }
    }
}

static void test_a_cut_name_is_announced_as_short()
{
    AdvertisingData data;
    data.setLocalName(std::string(40, 'n'));
    auto result = data.toData();
    TEST_ASSERT_EQUAL_UINT8(30, result[0]);
    TEST_ASSERT_EQUAL_HEX8(0x08, result[1]);
}

static void test_writes_an_address()
{
    TEST_ASSERT_EQUAL_STRING("66:55:44:33:22:01", BLEAddress(0x6655, 0x44332201).toString().c_str());
    TEST_ASSERT_EQUAL_STRING("0A", BLE_Utils::hexToString((uint8_t)10).c_str());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_reads_a_report);
    RUN_TEST(test_hides_the_characters_that_do_not_print);
    RUN_TEST(test_survives_malformed_data);
    RUN_TEST(test_survives_an_event_cut_anywhere);
    RUN_TEST(test_reads_the_longest_report);
    RUN_TEST(test_merges_the_reports_of_a_device);
    RUN_TEST(test_writes_the_advertising_data);
    RUN_TEST(test_the_lengths_match_what_is_sent);
    RUN_TEST(test_a_cut_name_is_announced_as_short);
    RUN_TEST(test_writes_an_address);
    return UNITY_END();
}
