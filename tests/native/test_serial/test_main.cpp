#include <unity.h>

#include "STM32Serial.h"

using namespace codal;

namespace {

class Port : public STM32Serial {
  public:
    using STM32Serial::disableInterrupt;
    using STM32Serial::enableInterrupt;
    using STM32Serial::setBaudrate;
    uint32_t speedOfSerial() const { return Serial::baudrate; }
    using STM32Serial::STM32Serial;
};

STM32Pin tx, rx;

}  // namespace

void setUp()
{
    fakePort       = nullptr;
    fakeIrqEnabled = false;
}
void tearDown() {}

// Serial wakes the fiber that sleeps in read(), and ignores what comes before its buffer exists.
static void gives_each_character_to_serial()
{
    Port port(tx, rx);
    port.init(115'200);

    TEST_ASSERT_TRUE(fakeReceive('a'));
    TEST_ASSERT_TRUE(fakeReceive('\n'));
    TEST_ASSERT_TRUE(fakeReceive('\xE9'));
    TEST_ASSERT_EQUAL_STRING("a\n\xE9", port.received.c_str());
}

// Serial does this while it prepares a wait: a character must come before or after, not in between.
static void holds_the_reception_while_it_is_disabled()
{
    Port port(tx, rx);
    port.init(115'200);

    port.disableInterrupt(RxInterrupt);
    TEST_ASSERT_FALSE(fakeReceive('a'));

    port.enableInterrupt(RxInterrupt);
    TEST_ASSERT_TRUE(fakeReceive('a'));
    TEST_ASSERT_EQUAL_STRING("a", port.received.c_str());
}

static void the_end_of_a_transmission_leaves_the_reception_on()
{
    Port port(tx, rx);
    port.init(115'200);

    port.disableInterrupt(TxInterrupt);
    TEST_ASSERT_TRUE(fakeReceive('a'));
}

// A new speed stops the port and starts it again: the reception must start again too.
static void a_new_speed_leaves_the_reception_on()
{
    Port port(tx, rx);
    port.init(115'200);

    TEST_ASSERT_EQUAL(DEVICE_OK, port.setBaudrate(9'600));
    TEST_ASSERT_TRUE(fakeReceive('a'));
    TEST_ASSERT_EQUAL_STRING("a", port.received.c_str());
}

static void serial_knows_the_speed_of_the_start()
{
    Port port(tx, rx);
    port.init(9'600);
    TEST_ASSERT_EQUAL(9'600, port.speedOfSerial());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(gives_each_character_to_serial);
    RUN_TEST(holds_the_reception_while_it_is_disabled);
    RUN_TEST(the_end_of_a_transmission_leaves_the_reception_on);
    RUN_TEST(a_new_speed_leaves_the_reception_on);
    RUN_TEST(serial_knows_the_speed_of_the_start);
    return UNITY_END();
}
