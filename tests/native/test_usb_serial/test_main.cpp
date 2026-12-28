#include <unity.h>

// Both in the same file: each has its own guard.
#include "STM32USBSerial.h"
#include "STM32WebUSB.h"
#include "fake_usb.h"

using namespace codal;

namespace {

template <class Base>
class Port : public Base {
  public:
    using Base::disableInterrupt;
    using Base::enableInterrupt;
};

// The interrupt knows the first port only: one of each for all the tests.
Port<STM32USBSerial> usbSerial;
Port<STM32WebUSB> webUsb;

// Serial wakes the fiber that sleeps in read(), and ignores what comes before its buffer exists.
template <class P>
void gives_each_character_to_serial(P& port, FakeUsb& usb)
{
    port.init();

    TEST_ASSERT_TRUE(fakeReceive(usb, "a"));
    TEST_ASSERT_TRUE(fakeReceive(usb, "bc\n\xE9"));
    TEST_ASSERT_EQUAL_STRING("abc\n\xE9", port.received.c_str());
}

// Serial does this while it prepares a wait: a packet must come before or after, not in between.
template <class P>
void holds_the_reception_while_it_is_disabled(P& port, FakeUsb& usb)
{
    port.init();

    port.disableInterrupt(TxInterrupt);
    TEST_ASSERT_TRUE(fakeReceive(usb, "a"));

    port.disableInterrupt(RxInterrupt);
    TEST_ASSERT_FALSE(fakeReceive(usb, "b"));

    port.enableInterrupt(RxInterrupt);
    TEST_ASSERT_TRUE(fakeReceive(usb, "c"));
    TEST_ASSERT_EQUAL_STRING("ac", port.received.c_str());
}

void usb_serial_gives_each_character_to_serial()
{
    gives_each_character_to_serial(usbSerial, fakeCdc);
}
void web_usb_gives_each_character_to_serial()
{
    gives_each_character_to_serial(webUsb, fakeWebUsb);
}
void usb_serial_holds_the_reception_while_it_is_disabled()
{
    holds_the_reception_while_it_is_disabled(usbSerial, fakeCdc);
}
void web_usb_holds_the_reception_while_it_is_disabled()
{
    holds_the_reception_while_it_is_disabled(webUsb, fakeWebUsb);
}

}  // namespace

void setUp()
{
    fakeUsbHeld = false;
    usbSerial.received.clear();
    webUsb.received.clear();
}
void tearDown() {}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(usb_serial_gives_each_character_to_serial);
    RUN_TEST(web_usb_gives_each_character_to_serial);
    RUN_TEST(usb_serial_holds_the_reception_while_it_is_disabled);
    RUN_TEST(web_usb_holds_the_reception_while_it_is_disabled);
    return UNITY_END();
}
