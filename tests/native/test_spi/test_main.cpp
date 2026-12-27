#include <STM32SPI.h>
#include <unity.h>

#include "ErrorNo.h"

using namespace codal;

static STM32Pin miso(4);
static STM32Pin mosi(5);
static STM32Pin sclk(1);

void setUp()
{
    fakeSpi  = FakeSpi();
    fakePins.clear();
    // TXE and RXNE, never BSY: endTransaction() reads back the byte that it wrote.
    fakeSpi1 = {0, 0, 0x3, 0};
}
void tearDown() {}

static std::vector<uint8_t> image(size_t length)
{
    std::vector<uint8_t> bytes(length);
    for (size_t i = 0; i < length; i++) bytes[i] = static_cast<uint8_t>(i * 7 + 1);
    return bytes;
}

static void assertSent(const std::vector<uint8_t>& bytes)
{
    TEST_ASSERT_EQUAL(bytes.size(), fakeSpi.sent.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes.data(), fakeSpi.sent.data(), bytes.size());
}

void sends_a_block_in_order()
{
    STM32SPI spi(miso, mosi, sclk);
    const auto bytes = image(1000);
    spi.beginTransaction();
    TEST_ASSERT_EQUAL(DEVICE_OK, spi.transfer(bytes.data(), bytes.size()));
    assertSent(bytes);
    TEST_ASSERT_EQUAL(500, fakeSpi.pairs);
    TEST_ASSERT_FALSE(fakeSpi.sentWhileClosed);
    TEST_ASSERT_TRUE(fakeSpi.deepest <= 4);
}

void sends_an_odd_number_of_bytes()
{
    STM32SPI spi(miso, mosi, sclk);
    spi.beginTransaction();
    const auto bytes = image(7);
    spi.transfer(bytes.data(), 7);
    assertSent(bytes);

    fakeSpi = FakeSpi();
    spi.transfer(bytes.data(), 1);
    assertSent({bytes[0]});
}

// The bytes may start anywhere: a part of an image.
void sends_from_an_odd_address()
{
    STM32SPI spi(miso, mosi, sclk);
    const auto bytes = image(12);
    spi.beginTransaction();
    spi.transfer(bytes.data() + 1, 10);
    assertSent({bytes.begin() + 1, bytes.begin() + 11});
}

void is_over_when_it_returns()
{
    STM32SPI spi(miso, mosi, sclk);
    const auto bytes = image(100);
    spi.beginTransaction();
    spi.transfer(bytes.data(), bytes.size());
    TEST_ASSERT_TRUE(fakeSpi.tx.empty());
    TEST_ASSERT_TRUE(fakeSpi.rx.empty());
    TEST_ASSERT_FALSE(fakeSpi.overrun);
    TEST_ASSERT_TRUE(spi.endTransaction().empty());
    TEST_ASSERT_FALSE(fakeSpi1.CR1 & SPI_CR1_SPE);
}

void refuses_outside_a_transaction()
{
    STM32SPI spi(miso, mosi, sclk);
    const uint8_t byte = 1;
    TEST_ASSERT_EQUAL(DEVICE_INVALID_STATE, spi.transfer(&byte, 1));
    spi.beginTransaction();
    TEST_ASSERT_EQUAL(DEVICE_INVALID_PARAMETER, spi.transfer(nullptr, 1));
    TEST_ASSERT_EQUAL(DEVICE_OK, spi.transfer(nullptr, 0));
    spi.endTransaction();
    TEST_ASSERT_EQUAL(DEVICE_INVALID_STATE, spi.transfer(&byte, 1));
    TEST_ASSERT_TRUE(fakeSpi.sent.empty());
}

void keeps_the_answers_of_write_transaction()
{
    STM32SPI spi(miso, mosi, sclk);
    const auto bytes = image(10);
    spi.beginTransaction();
    spi.writeTransaction(0x42);
    spi.transfer(bytes.data(), bytes.size());
    const auto answers = spi.endTransaction();
    TEST_ASSERT_EQUAL(1, answers.size());
    TEST_ASSERT_EQUAL_HEX8(0x42, answers[0]);
}

void keeps_the_transfer_of_the_model()
{
    STM32SPI spi(miso, mosi, sclk);
    uint8_t byte = 0;
    TEST_ASSERT_EQUAL(1234, spi.transfer(&byte, 1, &byte, 1));
}

void leaves_the_miso_pin_when_disabled()
{
    STM32SPI spi(miso, mosi, sclk);
    spi.disableMISO();
    spi.beginTransaction();
    TEST_ASSERT_EQUAL(2, fakePins.size());
    TEST_ASSERT_EQUAL(1, fakePins[0].Pin);
    TEST_ASSERT_EQUAL(5, fakePins[1].Pin);
}

void gives_fast_edges_to_the_pins()
{
    STM32SPI spi(miso, mosi, sclk);
    spi.beginTransaction();
    TEST_ASSERT_EQUAL(3, fakePins.size());
    for (const auto& pin : fakePins) TEST_ASSERT_EQUAL(GPIO_SPEED_FREQ_VERY_HIGH, pin.Speed);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(sends_a_block_in_order);
    RUN_TEST(sends_an_odd_number_of_bytes);
    RUN_TEST(sends_from_an_odd_address);
    RUN_TEST(is_over_when_it_returns);
    RUN_TEST(refuses_outside_a_transaction);
    RUN_TEST(keeps_the_answers_of_write_transaction);
    RUN_TEST(keeps_the_transfer_of_the_model);
    RUN_TEST(leaves_the_miso_pin_when_disabled);
    RUN_TEST(gives_fast_edges_to_the_pins);
    return UNITY_END();
}
