#include <unity.h>

#include "drivers/pcm_utils.h"
#include "pdm2pcm.h"

void setUp() {}
void tearDown() {}

static std::vector<int16_t> convert(uint16_t word, uint16_t hipass = 0, uint16_t gain = 1, uint16_t size = 64)
{
    std::vector<uint16_t> data(size, word);
    return PDM2PCM(16, 2, hipass, gain).convert(data.data(), data.size());
}

static void test_the_number_of_samples()
{
    TEST_ASSERT_EQUAL_size_t(24, convert(0x5555).size());
    TEST_ASSERT_EQUAL_size_t(0, convert(0x5555, 0, 1, 16).size());
    TEST_ASSERT_EQUAL_size_t(0, convert(0x5555, 0, 1, 0).size());
}

static void test_half_of_the_bits_is_silence()
{
    for (int16_t sample : convert(0x5555)) TEST_ASSERT_INT16_WITHIN(1, 0, sample);
}

// The two ends of the scale have opposite signs.
static void test_the_ends_of_the_scale()
{
    for (int16_t sample : convert(0x0000)) TEST_ASSERT_EQUAL_INT16(-32'767, sample);
    for (int16_t sample : convert(0xFFFF)) TEST_ASSERT_INT16_WITHIN(1, 32'767, sample);
}

static void test_the_gain_saturates()
{
    for (int16_t sample : convert(0x7777, 0, 100)) TEST_ASSERT_EQUAL_INT16(32'767, sample);
    for (int16_t sample : convert(0x1111, 0, 100)) TEST_ASSERT_EQUAL_INT16(-32'768, sample);
}

static void test_the_offset_is_removed()
{
    for (int16_t sample : convert(0x5555, 100)) TEST_ASSERT_INT16_WITHIN(1, -100, sample);
    for (int16_t sample : convert(0x0000, 100)) TEST_ASSERT_EQUAL_INT16(-32'768, sample);
}

static void test_the_level()
{
    std::vector<int16_t> data = {1'000, -1'000, 1'000, -1'000};
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 60.0f, PCMUtils::toDecibel(data));
}

static void test_the_level_of_silence_and_of_nothing()
{
    std::vector<int16_t> silence(4, 0), nothing;
    TEST_ASSERT_EQUAL_FLOAT(-INFINITY, PCMUtils::toDecibel(silence));
    TEST_ASSERT_EQUAL_FLOAT(-INFINITY, PCMUtils::toDecibel(nothing));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_the_number_of_samples);
    RUN_TEST(test_half_of_the_bits_is_silence);
    RUN_TEST(test_the_ends_of_the_scale);
    RUN_TEST(test_the_gain_saturates);
    RUN_TEST(test_the_offset_is_removed);
    RUN_TEST(test_the_level);
    RUN_TEST(test_the_level_of_silence_and_of_nothing);
    return UNITY_END();
}
