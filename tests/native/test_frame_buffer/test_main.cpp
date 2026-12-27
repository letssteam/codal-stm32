#include <unity.h>

#include <memory>

#include "frameBuffer.h"

using codal::FrameBuffer;

// The sizes of the screens, then sizes that do not fill the last byte.
struct Size {
    unsigned width, height;
};
static const Size SIZES[]                  = {{128, 128}, {128, 64}, {240, 240}, {13, 11}, {1, 1}};
static const FrameBuffer::Format FORMATS[] = {FrameBuffer::MONO_VLSB, FrameBuffer::GS4_HMSB};

static std::unique_ptr<FrameBuffer> image;

void setUp()
{
    image = std::make_unique<FrameBuffer>(32, 32, FrameBuffer::GS4_HMSB);
}

void tearDown()
{
    image.reset();
}

static int litPixels()
{
    int count = 0;
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) count += image->getPixelColor(x, y) > 0;
    return count;
}

static void test_is_black_at_first()
{
    TEST_ASSERT_EQUAL_INT(0, litPixels());
}

// Each pixel alone: the others do not change, whatever the size and the format.
static void test_draws_each_pixel()
{
    for (auto size : SIZES) {
        for (auto format : FORMATS) {
            FrameBuffer fb(size.width, size.height, format);
            const unsigned color = format == FrameBuffer::GS4_HMSB ? 9 : 1;
            fb.fill(0);
            for (unsigned y = 0; y < size.height; y++) {
                for (unsigned x = 0; x < size.width; x++) {
                    fb.drawPixel(x, y, color);
                    TEST_ASSERT_EQUAL_UINT16(color, fb.getPixelColor(x, y));
                    if (x + 1 < size.width) TEST_ASSERT_EQUAL_UINT16(0, fb.getPixelColor(x + 1, y));
                    if (y + 1 < size.height) TEST_ASSERT_EQUAL_UINT16(0, fb.getPixelColor(x, y + 1));
                    fb.drawPixel(x, y, 0);
                    TEST_ASSERT_EQUAL_UINT16(0, fb.getPixelColor(x, y));
                }
            }
        }
    }
}

static void test_ignores_what_is_outside()
{
    image->drawPixel(32, 0, 15);
    image->drawPixel(0, 32, 15);
    image->drawPixel(-1, -1, 15);
    TEST_ASSERT_EQUAL_INT(0, litPixels());
    TEST_ASSERT_EQUAL_UINT16(0, image->getPixelColor(32, 0));
}

static void test_fills()
{
    image->fill(1);
    TEST_ASSERT_EQUAL_INT(32 * 32, litPixels());
}

static void test_takes_no_more_data_than_its_size()
{
    uint8_t data[1'000];
    memset(data, 0xFF, sizeof(data));
    image->setData(data, sizeof(data));
    TEST_ASSERT_EQUAL_INT(32 * 32, litPixels());
}

static void test_draws_every_character()
{
    for (int c = 0; c < 256; c++) image->drawChar((char)c, 0, 0, 15);
    image->fill(0);
    image->drawText("I", 0, 0, 15);
    TEST_ASSERT_GREATER_THAN(0, litPixels());
    image->drawText("Too long for this screen", 20, 28, 15);
}

static void test_draws_segments()
{
    image->drawSegment(2, 3, 11, 3, 1, 15);
    TEST_ASSERT_EQUAL_INT(10, litPixels());
    image->fill(0);
    image->drawSegment(3, 11, 3, 2, 1, 15);
    TEST_ASSERT_EQUAL_INT(10, litPixels());
    image->fill(0);
    image->drawSegment(0, 0, 9, 9, 1, 15);
    TEST_ASSERT_EQUAL_INT(10, litPixels());
    for (int i = 0; i < 10; i++) TEST_ASSERT_EQUAL_UINT16(15, image->getPixelColor(i, i));
}

static void test_a_segment_between_equal_points_is_a_point()
{
    image->drawSegment(5, 6, 5, 6, 1, 15);
    TEST_ASSERT_EQUAL_INT(1, litPixels());
    TEST_ASSERT_EQUAL_UINT16(15, image->getPixelColor(5, 6));
}

static void test_a_line_crosses_the_screen()
{
    image->drawLine(5, 6, 9, 6, 1, 15);
    TEST_ASSERT_EQUAL_INT(32, litPixels());
    image->fill(0);
    image->drawLine(5, 6, 5, 9, 1, 15);
    TEST_ASSERT_EQUAL_INT(32, litPixels());
}

static void test_a_line_between_equal_points_is_a_point()
{
    image->drawLine(5, 6, 5, 6, 1, 15);
    TEST_ASSERT_EQUAL_INT(1, litPixels());
    TEST_ASSERT_EQUAL_UINT16(15, image->getPixelColor(5, 6));
}

static void test_a_line_ends_on_a_wide_image()
{
    FrameBuffer wide(300, 8, FrameBuffer::MONO_VLSB);
    wide.fill(0);
    wide.drawLine(0, 2, 10, 2, 1, 1);
    TEST_ASSERT_EQUAL_UINT16(1, wide.getPixelColor(255, 2));
}

static void test_draws_the_outline_of_a_rectangle()
{
    image->drawRectangle(2, 3, 11, 8, false, 15);
    TEST_ASSERT_EQUAL_INT(2 * 10 + 2 * 4, litPixels());
}

// Every shape, on the screen, across its edges, outside, and reduced to nothing.
static void test_the_shapes_stay_inside_the_image()
{
    for (int x : {-40, 0, 16, 31, 60}) {
        for (int size : {0, 1, 2, 10, 50}) {
            for (bool fill : {false, true}) {
                image->drawCircle(x, 16, size, fill, 15);
                image->drawEllipse(size, 5, x, 31, fill, 15);
                if (x >= 0) image->drawSquare(x, x, size, fill, 15);
            }
            image->drawArc(x, x, size, 0, 360, 15);
            image->drawSegment(x, 0, x + size, 100, 3, 15);
            image->drawLine(x, 0, x + size, 100, 3, 15);
            if (x >= 0) {
                for (int sides : {0, 2, 3, 6, 255}) image->drawPolygon(x, x, sides, size, 1, 15);
                image->drawBezierCurve(x, 0, 16, size, 31, x, 15);
                image->drawMatrix(std::vector<std::vector<uint16_t>>(size, std::vector<uint16_t>(size, 15)), x, x);
            }
        }
    }
}

static void test_a_circle_has_its_four_ends()
{
    image->drawCircle(16, 16, 8, false, 15);
    TEST_ASSERT_EQUAL_UINT16(15, image->getPixelColor(16, 8));
    TEST_ASSERT_EQUAL_UINT16(15, image->getPixelColor(16, 24));
    TEST_ASSERT_EQUAL_UINT16(15, image->getPixelColor(8, 16));
    TEST_ASSERT_EQUAL_UINT16(15, image->getPixelColor(24, 16));
    TEST_ASSERT_EQUAL_UINT16(0, image->getPixelColor(16, 16));
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_is_black_at_first);
    RUN_TEST(test_draws_each_pixel);
    RUN_TEST(test_ignores_what_is_outside);
    RUN_TEST(test_fills);
    RUN_TEST(test_takes_no_more_data_than_its_size);
    RUN_TEST(test_draws_every_character);
    RUN_TEST(test_draws_segments);
    RUN_TEST(test_a_segment_between_equal_points_is_a_point);
    RUN_TEST(test_a_line_crosses_the_screen);
    RUN_TEST(test_a_line_between_equal_points_is_a_point);
    RUN_TEST(test_a_line_ends_on_a_wide_image);
    RUN_TEST(test_draws_the_outline_of_a_rectangle);
    RUN_TEST(test_the_shapes_stay_inside_the_image);
    RUN_TEST(test_a_circle_has_its_four_ends);
    return UNITY_END();
}
