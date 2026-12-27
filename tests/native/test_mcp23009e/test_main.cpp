#include "MessageBus.h"
#include "fixture.h"
#include "mcp23009-e.h"

using namespace codal;

// Reading GPIO gives the level of the pins, writing it changes the output register (OLAT).
class Expander : public FakeSensor {
  public:
    void onWrite(const std::vector<uint8_t>& bytes) override
    {
        uint8_t pins = registers[MCP_GPIO_REGISTER];
        FakeSensor::onWrite(bytes);
        if (bytes.size() == 2 && bytes[0] == MCP_GPIO_REGISTER) {
            registers[MCP_OLAT_REGISTER] = bytes[1];
            registers[MCP_GPIO_REGISTER] = pins;
        }
    }
};

Expander sensor;
STM32Pin resetPin, interruptPin(42);

void setUp()
{
    emptyBus();
    sensor                               = Expander();
    sensor.registers[MCP_IODIR_REGISTER] = 0xFF;  // every pin is an input after a reset
    fakeBus[0x40]                        = &sensor;
}
void tearDown() {}

void resets_and_listens_to_its_pin()
{
    MCP23009E mcp(bus, 0x40, resetPin, interruptPin);
    TEST_ASSERT_EQUAL(1, resetPin.level);
    TEST_ASSERT_EQUAL(42, fakeMessageBus.listenedId);
    TEST_ASSERT_EQUAL(DEVICE_PIN_EVT_FALL, fakeMessageBus.listenedValue);
}

void sets_up_one_pin()
{
    MCP23009E mcp(bus, 0x40, resetPin, interruptPin);
    mcp.setup(3, MCP_DIR::OUTPUT, MCP_PULLUP::PULLUP, MCP_POL::OPPOSITE);
    TEST_ASSERT_EQUAL_HEX8(0xF7, mcp.getIODIR());
    TEST_ASSERT_EQUAL_HEX8(0x08, mcp.getGPPU());
    TEST_ASSERT_EQUAL_HEX8(0x08, mcp.getIPOL());
    mcp.setup(8, MCP_DIR::OUTPUT);
    TEST_ASSERT_EQUAL_HEX8(0xF7, mcp.getIODIR());
}

void does_not_drive_an_input()
{
    MCP23009E mcp(bus, 0x40, resetPin, interruptPin);
    mcp.setLevel(2, MCP_LOGIC_LEVEL::HIGH);
    TEST_ASSERT_EQUAL_HEX8(0, sensor.registers[MCP_OLAT_REGISTER]);
}

// The outputs are open drain: something else may hold a released pin low.
void a_pin_held_low_keeps_its_own_setting()
{
    MCP23009E mcp(bus, 0x40, resetPin, interruptPin);
    sensor.registers[MCP_IODIR_REGISTER] = 0x00;
    sensor.registers[MCP_GPIO_REGISTER]  = 0x00;
    mcp.setLevel(0, MCP_LOGIC_LEVEL::HIGH);
    mcp.setLevel(1, MCP_LOGIC_LEVEL::HIGH);
    TEST_ASSERT_EQUAL_HEX8(0x03, sensor.registers[MCP_OLAT_REGISTER]);
}

// The levels of the inputs must not be written in the output register.
void the_inputs_do_not_change_the_outputs()
{
    MCP23009E mcp(bus, 0x40, resetPin, interruptPin);
    sensor.registers[MCP_IODIR_REGISTER] = 0xFE;
    sensor.registers[MCP_GPIO_REGISTER]  = 0xF0;
    mcp.setLevel(0, MCP_LOGIC_LEVEL::HIGH);
    TEST_ASSERT_EQUAL_HEX8(0x01, sensor.registers[MCP_OLAT_REGISTER]);
}

void calls_the_functions_of_the_pin_that_changed()
{
    MCP23009E mcp(bus, 0x40, resetPin, interruptPin);
    int falls = 0, rises = 0, changes = 0, others = 0;
    mcp.interruptOnFalling(1, [&]() { falls++; });
    mcp.interruptOnRaising(1, [&]() { rises++; });
    mcp.interruptOnChange(1, [&](MCP_LOGIC_LEVEL) { changes++; });
    mcp.interruptOnChange(2, [&](MCP_LOGIC_LEVEL) { others++; });
    TEST_ASSERT_EQUAL_HEX8(0x06, mcp.getGPINTEN());

    sensor.registers[MCP_INTF_REGISTER] = 0x02;
    fakeMessageBus.fire();
    sensor.registers[MCP_GPIO_REGISTER] = 0x02;
    fakeMessageBus.fire();

    TEST_ASSERT_EQUAL(1, falls);
    TEST_ASSERT_EQUAL(1, rises);
    TEST_ASSERT_EQUAL(2, changes);
    TEST_ASSERT_EQUAL(0, others);

    mcp.disableInterrupt(1);
    fakeMessageBus.fire();
    TEST_ASSERT_EQUAL(2, changes);
    TEST_ASSERT_EQUAL_HEX8(0x04, mcp.getGPINTEN());
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(resets_and_listens_to_its_pin);
    RUN_TEST(sets_up_one_pin);
    RUN_TEST(does_not_drive_an_input);
    RUN_TEST(a_pin_held_low_keeps_its_own_setting);
    RUN_TEST(the_inputs_do_not_change_the_outputs);
    RUN_TEST(calls_the_functions_of_the_pin_that_changed);
    return UNITY_END();
}
