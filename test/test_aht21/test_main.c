#include <unity.h>

#include "aht21_frame.h"

#include <string.h>

/*
 * Independent vector source: generated with this short Python reference, using
 * the documented AHT21 bit layout and integer conversion equations (not the C
 * implementation):
 *
 * def crc8(data):
 *     c = 0xff
 *     for x in data:
 *         c ^= x
 *         for _ in range(8): c = ((c << 1) ^ (0x31 if c & 0x80 else 0)) & 0xff
 *     return c
 *
 * h, t = 0x40000, 0x60000
 * p = [0x18, h >> 12, (h >> 4) & 255,
 *      ((h & 15) << 4) | (t >> 16), (t >> 8) & 255, t & 255]
 * p.append(crc8(p))
 * rh_x100 = min(10000, (h * 10000) >> 20)
 * t_x100 = ((t * 20000) >> 20) - 5000
 *
 * For raw humidity 0x40000 and temperature 0x60000, the frame is
 * [18,40,00,06,00,00,51], yielding RH=2500 and T=2500 (both x100).
 * For raw humidity/temperature zero the frame is [18,00,00,00,00,00,35],
 * yielding RH=0 and T=-5000. For maximum raw fields it is
 * [18,ff,ff,ff,ff,ff,17], yielding RH=9999 and T=14999.
 * For temperature raw 0x3fefa the frame is [18,00,00,03,fe,fa,d3],
 * yielding T=-5 (x100), used to verify the -0.05 sign formatting case.
 * Changing status to 0x98 and recomputing CRC gives [98,40,00,06,00,00,bd],
 * a valid-CRC busy frame.
 */

static const uint8_t nominal_frame[7] =
    {0x18U, 0x40U, 0x00U, 0x06U, 0x00U, 0x00U, 0x51U};

void setUp(void) {}
void tearDown(void) {}

static void test_python_reference_frame(void)
{
    AHT21_Reading reading = {0};
    TEST_ASSERT_EQUAL_UINT8(0x51U, AHT21_Crc8(nominal_frame, 6U));
    TEST_ASSERT_EQUAL(AHT21_FRAME_OK, AHT21_ParseFrame(nominal_frame, &reading));
    TEST_ASSERT_EQUAL_INT32(2500, reading.temperature_x100);
    TEST_ASSERT_EQUAL_UINT16(2500U, reading.humidity_x100);
    TEST_ASSERT_EQUAL_UINT8(1U, reading.calibrated);
}

static void test_bad_crc_is_rejected(void)
{
    uint8_t frame[7];
    AHT21_Reading reading = {0};
    (void)memcpy(frame, nominal_frame, sizeof(frame));
    frame[6] ^= 1U;
    TEST_ASSERT_EQUAL(AHT21_FRAME_CRC_ERROR, AHT21_ParseFrame(frame, &reading));
}

static void test_busy_frame_with_valid_crc_is_rejected(void)
{
    const uint8_t frame[7] =
        {0x98U, 0x40U, 0x00U, 0x06U, 0x00U, 0x00U, 0xBDU};
    AHT21_Reading reading = {0};
    TEST_ASSERT_EQUAL_UINT8(0xBDU, AHT21_Crc8(frame, 6U));
    TEST_ASSERT_EQUAL(AHT21_FRAME_BUSY, AHT21_ParseFrame(frame, &reading));
}

static void test_zero_raw_values(void)
{
    const uint8_t frame[7] =
        {0x18U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x35U};
    AHT21_Reading reading = {0};
    TEST_ASSERT_EQUAL(AHT21_FRAME_OK, AHT21_ParseFrame(frame, &reading));
    TEST_ASSERT_EQUAL_INT32(-5000, reading.temperature_x100);
    TEST_ASSERT_EQUAL_UINT16(0U, reading.humidity_x100);
}

static void test_maximum_raw_values_are_bounded(void)
{
    const uint8_t frame[7] =
        {0x18U, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0x17U};
    AHT21_Reading reading = {0};
    TEST_ASSERT_EQUAL(AHT21_FRAME_OK, AHT21_ParseFrame(frame, &reading));
    TEST_ASSERT_EQUAL_INT32(14999, reading.temperature_x100);
    TEST_ASSERT_EQUAL_UINT16(9999U, reading.humidity_x100);
}

static void test_negative_temperature_and_minus_zero_format(void)
{
    const uint8_t frame[7] =
        {0x18U, 0x00U, 0x00U, 0x03U, 0xFEU, 0xFAU, 0xD3U};
    AHT21_Reading reading = {0};
    char formatted[16];
    TEST_ASSERT_EQUAL(AHT21_FRAME_OK, AHT21_ParseFrame(frame, &reading));
    TEST_ASSERT_EQUAL_INT32(-5, reading.temperature_x100);
    TEST_ASSERT_EQUAL(5, AHT21_FormatTemperature(reading.temperature_x100,
                                                 formatted, sizeof(formatted)));
    TEST_ASSERT_EQUAL_STRING("-0.05", formatted);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_python_reference_frame);
    RUN_TEST(test_bad_crc_is_rejected);
    RUN_TEST(test_busy_frame_with_valid_crc_is_rejected);
    RUN_TEST(test_zero_raw_values);
    RUN_TEST(test_maximum_raw_values_are_bounded);
    RUN_TEST(test_negative_temperature_and_minus_zero_format);
    return UNITY_END();
}
