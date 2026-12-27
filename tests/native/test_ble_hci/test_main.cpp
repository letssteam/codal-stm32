#include <unity.h>

#include <cstring>
#include <vector>

#include "BLEDevice.h"
#include "CodalCompat.h"
#include "clock.h"

// A radio whose bytes and answers are written by the test.
class FakeRadio : public HCI {
  public:
    std::deque<uint8_t> incoming;
    std::vector<uint8_t> answer = {0};
    std::vector<OpCodeCommand> commands;
    std::vector<uint8_t> lastArgs;
    std::vector<uint8_t> randomAddress;

    bool init() override { return true; }
    void resetHardware() override {}
    size_t events() { return eventPackets.size(); }
    const EventPacket& lastEvent() { return eventPackets.front(); }

  protected:
    std::vector<uint8_t> sendCommand(OpCodeCommand command, uint8_t nbArgs, const uint8_t* args) override
    {
        commands.push_back(command);
        lastArgs.assign(args, args + nbArgs);
        if (command == OpCodeCommand::LE_SET_RANDOM_ADDRESS) randomAddress = lastArgs;
        return answer;
    }
    void readBytes(uint8_t* data, uint8_t size) override
    {
        for (uint8_t i = 0; i < size; i++) {
            data[i] = incoming.front();
            incoming.pop_front();
        }
    }
    uint8_t available() override { return incoming.size() > 255 ? 255 : incoming.size(); }
};

static FakeRadio* radio;

void setUp()
{
    fakeMillis        = 0;
    codal::fakeRandom = 0;
    radio             = new FakeRadio();
}

void tearDown()
{
    delete radio;
}

static void receive(const std::vector<uint8_t>& bytes)
{
    radio->incoming.insert(radio->incoming.end(), bytes.begin(), bytes.end());
}

// HCI event of an advertising report with `size` bytes of data
static std::vector<uint8_t> report(uint8_t size, uint8_t id)
{
    std::vector<uint8_t> event = {0x04, 0x3E, (uint8_t)(12 + size), 0x02, 1, 0, 1, id, 0, 0, 0, 0, 0, size};
    if (size > 0) {
        event.push_back(size - 1);
        event.resize(event.size() + size - 1, 0xFF);
    }
    event.push_back(0xC4);
    return event;
}

static void test_reads_an_event()
{
    receive({0x04, 0x0E, 4, 1, 0x03, 0x0C, 0});
    radio->poll();
    TEST_ASSERT_EQUAL_size_t(1, radio->events());
    TEST_ASSERT_EQUAL_HEX8(0x0E, radio->lastEvent().eventCode);
    TEST_ASSERT_EQUAL_size_t(4, radio->lastEvent().params.size());
}

// The bytes come when they want: an event cut anywhere is completed by a later poll.
static void test_reads_an_event_received_in_two_parts()
{
    const std::vector<uint8_t> event = {0x04, 0x0E, 4, 1, 0x03, 0x0C, 0};
    for (size_t cut = 1; cut < event.size(); cut++) {
        FakeRadio two;
        two.incoming.assign(event.begin(), event.begin() + cut);
        two.poll();
        TEST_ASSERT_EQUAL_size_t(0, two.events());
        two.incoming.assign(event.begin() + cut, event.end());
        two.poll();
        TEST_ASSERT_EQUAL_size_t(1, two.events());
        TEST_ASSERT_EQUAL_size_t(4, two.lastEvent().params.size());
    }
}

static void test_reads_a_burst_of_reports()
{
    for (uint8_t i = 0; i < 10; i++) receive(report(31, i));
    for (int i = 0; i < 20; i++) radio->poll();
    TEST_ASSERT_EQUAL_UINT8(10, radio->availableAdvReport());
    auto reports = radio->getAdvReports();
    for (uint8_t i = 0; i < 10; i++) TEST_ASSERT_EQUAL_UINT32(i, reports[i].address.getLSBAddress());
}

static void test_reads_the_longest_event()
{
    std::vector<uint8_t> event = {0x04, 0xFF, 255};
    event.resize(258, 1);
    receive(event);
    receive({0x04, 0x0E, 4, 1, 0x03, 0x0C, 0});
    for (int i = 0; i < 10; i++) radio->poll();
    TEST_ASSERT_EQUAL_size_t(2, radio->events());
}

static void test_ignores_what_it_does_not_know()
{
    receive({0x55, 0x02, 0x01, 0x00, 2, 0, 9, 9, 0x04, 0x0E, 4, 1, 0x03, 0x0C, 0});
    radio->poll();
    TEST_ASSERT_EQUAL_size_t(1, radio->events());
}

static void test_ignores_a_report_too_short_to_hold_an_address()
{
    receive({0x04, 0x3E, 1, 0x02});
    receive({0x04, 0x3E, 0});
    radio->poll();
    TEST_ASSERT_EQUAL_UINT8(0, radio->availableAdvReport());
}

static void test_forgets_the_old_events()
{
    receive({0x04, 0x0E, 1, 1});
    radio->poll();
    fakeMillis = 10'000;
    radio->poll();
    TEST_ASSERT_EQUAL_size_t(0, radio->events());
}

static void test_reads_the_address_of_the_radio()
{
    radio->answer = {0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    auto address  = radio->readBD_ADDR();
    TEST_ASSERT_EQUAL_HEX32(0x6655, address[0]);
    TEST_ASSERT_EQUAL_HEX32(0x44332211, address[1]);
}

static void test_the_commands_accept_any_answer()
{
    const std::vector<std::vector<uint8_t>> answers = {{}, {0}, {1}, {0, 1}, {0, 1, 2, 3}, {0, 1, 2, 3, 4, 5, 6}};
    for (auto& answer : answers) {
        radio->answer = answer;
        radio->readBD_ADDR();
        radio->leRand();
        radio->leReadBufferSize();
        radio->leReadAdvertisingPhysicalChannelTxPower();
        radio->leSetAdvertisingEnable(true);
    }
}

static void test_a_reset_succeeds_when_the_status_is_zero()
{
    radio->answer = {0};
    TEST_ASSERT_TRUE(radio->resetSoftware());
    radio->answer = {1};
    TEST_ASSERT_FALSE(radio->resetSoftware());
    radio->answer = {};
    TEST_ASSERT_FALSE(radio->resetSoftware());
}

static void test_never_sends_more_than_31_bytes_of_data()
{
    uint8_t data[255];
    memset(data, 7, sizeof(data));
    radio->leSetAdvertisingData(255, data);
    TEST_ASSERT_EQUAL_size_t(32, radio->lastArgs.size());
    TEST_ASSERT_EQUAL_UINT8(31, radio->lastArgs[0]);
    radio->leSetScanResponseData(255, data);
    TEST_ASSERT_EQUAL_UINT8(31, radio->lastArgs[0]);
}

static void test_keeps_the_scan_window_inside_the_interval()
{
    radio->leSetScanParameters(ScanType::ACTIVE, 10.0f, 20.0f, OwnAddressType::RANDOM,
                               ScanningFilterPolicy::BASIC_UNFILTERED);
    const uint8_t expected[] = {(uint8_t)ScanType::ACTIVE, 16, 0, 16, 0, (uint8_t)OwnAddressType::RANDOM, 0};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, radio->lastArgs.data(), sizeof(expected));
}

// Core specification, Vol 6, Part B, 1.3.2.1: the two high bits of a static random address are 1.
static void test_advertises_with_a_valid_random_address()
{
    for (int value : {0x00, 0x55, 0xFF}) {
        codal::fakeRandom = value;
        BLEDevice device(radio);
        TEST_ASSERT_TRUE(device.startAdvertising() == BLEDeviceError::SUCCESS);
        TEST_ASSERT_EQUAL_size_t(6, radio->randomAddress.size());
        TEST_ASSERT_EQUAL_HEX8(0xC0, radio->randomAddress[5] & 0xC0);
        TEST_ASSERT_EQUAL_HEX8(value, radio->randomAddress[0]);
        TEST_ASSERT_EQUAL_HEX8(value | 0xC0, radio->randomAddress[5]);
    }
}

static void test_a_scan_gives_the_devices_once()
{
    BLEDevice device(radio);
    TEST_ASSERT_TRUE(device.startScanning() == BLEDeviceError::SUCCESS);
    receive(report(0, 1));
    receive(report(0, 2));
    receive(report(0, 1));
    device.poll();
    TEST_ASSERT_EQUAL_size_t(2, device.getScanResult().size());
    TEST_ASSERT_EQUAL_size_t(0, device.getScanResult().size());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_reads_an_event);
    RUN_TEST(test_reads_an_event_received_in_two_parts);
    RUN_TEST(test_reads_a_burst_of_reports);
    RUN_TEST(test_reads_the_longest_event);
    RUN_TEST(test_ignores_what_it_does_not_know);
    RUN_TEST(test_ignores_a_report_too_short_to_hold_an_address);
    RUN_TEST(test_forgets_the_old_events);
    RUN_TEST(test_reads_the_address_of_the_radio);
    RUN_TEST(test_the_commands_accept_any_answer);
    RUN_TEST(test_a_reset_succeeds_when_the_status_is_zero);
    RUN_TEST(test_never_sends_more_than_31_bytes_of_data);
    RUN_TEST(test_keeps_the_scan_window_inside_the_interval);
    RUN_TEST(test_advertises_with_a_valid_random_address);
    RUN_TEST(test_a_scan_gives_the_devices_once);
    return UNITY_END();
}
