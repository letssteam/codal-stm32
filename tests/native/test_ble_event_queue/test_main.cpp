#include <unity.h>

#include "drivers/Bluetooth/BleInbox.h"

static BleEventQueue<3> queue;
static BleInbox inbox;

void setUp()
{
    queue = BleEventQueue<3>();
    inbox = BleInbox();
}

void tearDown() {}

static void fill(uint8_t* data, uint16_t size, uint8_t first)
{
    for (uint16_t i = 0; i < size; i++) data[i] = (uint8_t)(first + i);
}

static void test_is_empty_at_first()
{
    TEST_ASSERT_TRUE(queue.empty());
    queue.pop();
    TEST_ASSERT_TRUE(queue.empty());
}

static void test_gives_back_a_status()
{
    const uint8_t status[] = {1, 0x03, 0x0C, 0};
    TEST_ASSERT_TRUE(queue.push(0x0E, status, sizeof(status)));

    TEST_ASSERT_FALSE(queue.empty());
    TEST_ASSERT_EQUAL_HEX8(0x0E, queue.code());
    TEST_ASSERT_EQUAL_UINT8(sizeof(status), queue.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(status, queue.payload(), sizeof(status));
}

// The answer to READ_BD_ADDR: longer than the 4 bytes of TL_Evt_t.
static void test_keeps_the_whole_answer_and_the_order()
{
    const uint8_t address[] = {1, 0x09, 0x10, 0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    const uint8_t status[]  = {1, 0x03, 0x0C, 0};
    TEST_ASSERT_TRUE(queue.push(0x0E, address, sizeof(address)));
    TEST_ASSERT_TRUE(queue.push(0x0F, status, sizeof(status)));

    TEST_ASSERT_EQUAL_UINT8(sizeof(address), queue.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(address, queue.payload(), sizeof(address));

    queue.pop();
    TEST_ASSERT_EQUAL_HEX8(0x0F, queue.code());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(status, queue.payload(), sizeof(status));

    queue.pop();
    TEST_ASSERT_TRUE(queue.empty());
}

static void test_takes_the_longest_event()
{
    uint8_t data[255];
    fill(data, sizeof(data), 7);
    TEST_ASSERT_TRUE(queue.push(0x3E, data, sizeof(data)));
    TEST_ASSERT_EQUAL_UINT8(255, queue.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, queue.payload(), sizeof(data));
}

static void test_takes_an_event_without_payload()
{
    TEST_ASSERT_TRUE(queue.push(0x10, nullptr, 0));
    TEST_ASSERT_FALSE(queue.empty());
    TEST_ASSERT_EQUAL_UINT8(0, queue.size());
}

// A full queue refuses the new event and keeps the others.
static void test_refuses_what_does_not_fit()
{
    uint8_t data[255];
    int accepted = 0;
    fill(data, sizeof(data), 0);
    while (accepted < 100 && queue.push((uint8_t)accepted, data, sizeof(data))) accepted++;
    TEST_ASSERT_GREATER_THAN(0, accepted);
    TEST_ASSERT_LESS_THAN(100, accepted);

    for (int i = 0; i < accepted; i++) {
        TEST_ASSERT_EQUAL_UINT8(i, queue.code());
        TEST_ASSERT_EQUAL_HEX8_ARRAY(data, queue.payload(), sizeof(data));
        queue.pop();
    }
    TEST_ASSERT_TRUE(queue.empty());
    TEST_ASSERT_TRUE(queue.push(1, data, sizeof(data)));
}

static const uint8_t RESET_DONE[] = {1, 0x03, 0x0C, 0};
static const uint8_t REPORT[]     = {0x02, 1, 3, 0, 1, 2, 3, 4, 5, 6, 0, 0xC4};

static void test_gives_the_answer_of_a_command()
{
    const uint8_t address[] = {1, 0x09, 0x10, 0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    TEST_ASSERT_FALSE(inbox.hasAnswer());
    TEST_ASSERT_TRUE(inbox.receive(0x0E, address, sizeof(address)));

    TEST_ASSERT_TRUE(inbox.hasAnswer());
    TEST_ASSERT_EQUAL_HEX16(0x1009, inbox.answerOpcode());
    TEST_ASSERT_EQUAL_UINT8(7, inbox.answerSize());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(address + 3, inbox.answer(), 7);
    TEST_ASSERT_EQUAL_UINT8(0, inbox.available());

    inbox.dropAnswer();
    TEST_ASSERT_FALSE(inbox.hasAnswer());
}

// "Command status" has its status first, and the command after it.
static void test_gives_the_status_of_a_command()
{
    const uint8_t status[] = {0x0C, 1, 0x0D, 0x20};
    TEST_ASSERT_TRUE(inbox.receive(0x0F, status, sizeof(status)));
    TEST_ASSERT_EQUAL_HEX16(0x200D, inbox.answerOpcode());
    TEST_ASSERT_EQUAL_UINT8(1, inbox.answerSize());
    TEST_ASSERT_EQUAL_HEX8(0x0C, inbox.answer()[0]);
}

static void test_a_report_is_not_an_answer()
{
    TEST_ASSERT_TRUE(inbox.receive(0x3E, REPORT, sizeof(REPORT)));
    TEST_ASSERT_FALSE(inbox.hasAnswer());
    TEST_ASSERT_EQUAL_UINT8(3 + sizeof(REPORT), inbox.available());
}

static void test_an_answer_too_short_is_not_read()
{
    TEST_ASSERT_TRUE(inbox.receive(0x0E, RESET_DONE, 2));
    TEST_ASSERT_TRUE(inbox.receive(0x0F, RESET_DONE, 3));
    TEST_ASSERT_FALSE(inbox.hasAnswer());
}

static void test_reads_an_event_byte_after_byte()
{
    TEST_ASSERT_TRUE(inbox.receive(0x3E, REPORT, sizeof(REPORT)));
    TEST_ASSERT_TRUE(inbox.receive(0x10, nullptr, 0));

    uint8_t bytes[3 + sizeof(REPORT)];
    for (uint8_t& byte : bytes) {
        TEST_ASSERT_FALSE(inbox.eventIsRead());
        inbox.read(&byte, 1);
    }
    const uint8_t header[] = {0x04, 0x3E, sizeof(REPORT)};
    TEST_ASSERT_EQUAL_HEX8_ARRAY(header, bytes, 3);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(REPORT, bytes + 3, sizeof(REPORT));
    TEST_ASSERT_TRUE(inbox.eventIsRead());
    TEST_ASSERT_EQUAL_UINT8(0, inbox.available());

    inbox.dropEvent();
    TEST_ASSERT_EQUAL_UINT8(3, inbox.available());
    inbox.read(bytes, 3);
    TEST_ASSERT_EQUAL_HEX8(0x10, bytes[1]);
    TEST_ASSERT_TRUE(inbox.eventIsRead());
    inbox.dropEvent();
    TEST_ASSERT_EQUAL_UINT8(0, inbox.available());
    TEST_ASSERT_FALSE(inbox.eventIsRead());
}

// 258 bytes: more than available() can say at once.
static void test_reads_the_longest_event_in_two_times()
{
    uint8_t data[255], bytes[258];
    fill(data, sizeof(data), 3);
    TEST_ASSERT_TRUE(inbox.receive(0x3E, data, sizeof(data)));
    TEST_ASSERT_EQUAL_UINT8(255, inbox.available());
    inbox.read(bytes, 255);
    TEST_ASSERT_EQUAL_UINT8(3, inbox.available());
    inbox.read(bytes + 255, 200);
    TEST_ASSERT_TRUE(inbox.eventIsRead());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(data, bytes + 3, sizeof(data));
}

// A scan may bring more reports than the program reads: a command must still
// get its answer.
static void test_a_flood_of_reports_does_not_block_the_answers()
{
    int accepted = 0;
    while (accepted < 1'000 && inbox.receive(0x3E, REPORT, sizeof(REPORT))) accepted++;
    TEST_ASSERT_GREATER_THAN(10, accepted);
    TEST_ASSERT_LESS_THAN(1'000, accepted);

    TEST_ASSERT_TRUE(inbox.receive(0x0E, RESET_DONE, sizeof(RESET_DONE)));
    TEST_ASSERT_EQUAL_HEX16(0x0C03, inbox.answerOpcode());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_is_empty_at_first);
    RUN_TEST(test_gives_back_a_status);
    RUN_TEST(test_keeps_the_whole_answer_and_the_order);
    RUN_TEST(test_takes_the_longest_event);
    RUN_TEST(test_takes_an_event_without_payload);
    RUN_TEST(test_refuses_what_does_not_fit);
    RUN_TEST(test_gives_the_answer_of_a_command);
    RUN_TEST(test_gives_the_status_of_a_command);
    RUN_TEST(test_a_report_is_not_an_answer);
    RUN_TEST(test_an_answer_too_short_is_not_read);
    RUN_TEST(test_reads_an_event_byte_after_byte);
    RUN_TEST(test_reads_the_longest_event_in_two_times);
    RUN_TEST(test_a_flood_of_reports_does_not_block_the_answers);
    return UNITY_END();
}
