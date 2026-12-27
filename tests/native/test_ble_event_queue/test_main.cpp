#include <unity.h>

#include "drivers/Bluetooth/BleEventQueue.h"

static BleEventQueue queue;

void setUp()
{
    queue = BleEventQueue();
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

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_is_empty_at_first);
    RUN_TEST(test_gives_back_a_status);
    RUN_TEST(test_keeps_the_whole_answer_and_the_order);
    RUN_TEST(test_takes_the_longest_event);
    RUN_TEST(test_takes_an_event_without_payload);
    RUN_TEST(test_refuses_what_does_not_fit);
    return UNITY_END();
}
