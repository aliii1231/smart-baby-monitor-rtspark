#include <unity.h>

#include "sensor_math.h"

void setUp(void) {}
void tearDown(void) {}

/*
 * Reference values are independent of the C code under test:
 * - Gravity vector (0,0,+1g) gives tilt 0 degrees; (1g,0,1g) gives
 *   atan2(1,1)=45 degrees; (0,0,-1g) gives 180 degrees. A Python reference:
 *   import math
 *   for a in [(0,0,1000),(1000,0,1000),(0,0,-1000)]:
 *       print(round(math.degrees(math.atan2(math.hypot(a[0],a[1]),a[2]))*100))
 * - Lux uses AP3216C Rev0.86 range 1, 0.36 lux/count; 65535*0.36*100
 *   = 2,359,260 lux x100.
 * - AP3216C examples use the Rev0.86 packing formulas. Independently evaluated:
 *   ir=(0x12<<2)|(0x02&3)=74; als=(0x56<<8)|0x34=22068;
 *   ps=((0x23&0x3f)<<4)|(0x95&0x0f)=565; lux_x100=22068*36=794448.
 *   The maximum frame has IR=PS=1023 and ALS=65535. Zero bytes yield zero.
 * - Motion tests use exact Euclidean deltas at the software 150/75 mg
 *   trigger/clear thresholds.
 */
static void test_tilt_reference_vectors(void)
{
    uint16_t tilt = 999U;
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_TiltCentidegrees(0, 0, 1000, &tilt));
    TEST_ASSERT_EQUAL_UINT16(0U, tilt);
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_TiltCentidegrees(1000, 0, 1000, &tilt));
    TEST_ASSERT_INT_WITHIN(2, 4500, tilt);
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_TiltCentidegrees(0, 0, -1000, &tilt));
    TEST_ASSERT_EQUAL_UINT16(18000U, tilt);
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_TiltCentidegrees(1000, 0, 0, &tilt));
    TEST_ASSERT_EQUAL_UINT16(9000U, tilt);
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_TiltCentidegrees(-1000, 0, 1000, &tilt));
    TEST_ASSERT_EQUAL_UINT16(4500U, tilt);
}

static void test_zero_vector_is_invalid(void)
{
    uint16_t tilt = 1234U;
    TEST_ASSERT_EQUAL_UINT8(0U, SensorMath_TiltCentidegrees(0, 0, 0, &tilt));
    TEST_ASSERT_EQUAL_UINT16(1234U, tilt);
}

static void test_lux_range_one_upper_bound(void)
{
    TEST_ASSERT_EQUAL_UINT32(2359260U, SensorMath_LuxX100(65535U));
    TEST_ASSERT_EQUAL_UINT32(0U, SensorMath_LuxX100(0U));
    TEST_ASSERT_EQUAL_UINT32(167760U, SensorMath_LuxX100(0x1234U));
}

static void test_ap3216c_distinct_channels_and_byte_order(void)
{
    /* Register sequence 0x0A..0x0F: IR-L, IR-H, ALS-L, ALS-H, PS-L, PS-H. */
    const uint8_t registers[6] = {0x02U, 0x12U, 0x34U, 0x56U, 0x95U, 0x23U};
    SensorMath_AP3216CData decoded = {0};
    TEST_ASSERT_EQUAL(SENSOR_MATH_AP3216C_OK,
                      SensorMath_DecodeAP3216C(registers, &decoded));
    TEST_ASSERT_EQUAL_UINT16(74U, decoded.ir_raw);
    TEST_ASSERT_EQUAL_UINT16(22068U, decoded.als_counts);
    TEST_ASSERT_EQUAL_UINT16(565U, decoded.proximity_raw);
    TEST_ASSERT_EQUAL_UINT32(794448U, decoded.lux_x100);
    TEST_ASSERT_EQUAL_UINT8(1U, decoded.ir_valid);
    TEST_ASSERT_EQUAL_UINT8(1U, decoded.als_valid);
    TEST_ASSERT_EQUAL_UINT8(1U, decoded.proximity_valid);
}

static void test_ap3216c_overflow_marks_channels_invalid(void)
{
    /* IR_OF at 0x0A[7], 0x0E[6], and 0x0F[6]; masks exclude flag bits. */
    const uint8_t overflow_sources[3][6] = {
        {0x80U, 0U, 0U, 0U, 0U, 0U},
        {0U, 0U, 0U, 0U, 0x40U, 0U},
        {0U, 0U, 0U, 0U, 0U, 0x40U}
    };
    for (uint8_t index = 0U; index < 3U; ++index)
    {
        SensorMath_AP3216CData flag_data = {0};
        TEST_ASSERT_EQUAL(SENSOR_MATH_AP3216C_IR_OVERFLOW,
                          SensorMath_DecodeAP3216C(overflow_sources[index],
                                                   &flag_data));
        TEST_ASSERT_EQUAL_UINT8(0U, flag_data.ir_valid);
        TEST_ASSERT_EQUAL_UINT8(0U, flag_data.als_valid);
        TEST_ASSERT_EQUAL_UINT8(0U, flag_data.proximity_valid);
    }
    const uint8_t registers[6] = {0x82U, 0x01U, 0x34U, 0x12U, 0x45U, 0x63U};
    SensorMath_AP3216CData decoded = {0};
    TEST_ASSERT_EQUAL(SENSOR_MATH_AP3216C_IR_OVERFLOW,
                      SensorMath_DecodeAP3216C(registers, &decoded));
    TEST_ASSERT_EQUAL_UINT16(6U, decoded.ir_raw);
    TEST_ASSERT_EQUAL_UINT16(0x1234U, decoded.als_counts);
    TEST_ASSERT_EQUAL_UINT16(0x235U, decoded.proximity_raw);
    TEST_ASSERT_EQUAL_UINT8(0U, decoded.ir_valid);
    TEST_ASSERT_EQUAL_UINT8(0U, decoded.als_valid);
    TEST_ASSERT_EQUAL_UINT8(0U, decoded.proximity_valid);
}

static void test_ap3216c_maximum_channel_values(void)
{
    const uint8_t registers[6] = {0x03U, 0xFFU, 0xFFU, 0xFFU, 0x0FU, 0x3FU};
    SensorMath_AP3216CData decoded = {0};
    TEST_ASSERT_EQUAL(SENSOR_MATH_AP3216C_OK,
                      SensorMath_DecodeAP3216C(registers, &decoded));
    TEST_ASSERT_EQUAL_UINT16(1023U, decoded.ir_raw);
    TEST_ASSERT_EQUAL_UINT16(65535U, decoded.als_counts);
    TEST_ASSERT_EQUAL_UINT16(1023U, decoded.proximity_raw);
    TEST_ASSERT_EQUAL_UINT32(2359260U, decoded.lux_x100);
}

static void test_ap3216c_all_zero_registers(void)
{
    const uint8_t registers[6] = {0U, 0U, 0U, 0U, 0U, 0U};
    SensorMath_AP3216CData decoded = {0};
    TEST_ASSERT_EQUAL(SENSOR_MATH_AP3216C_OK,
                      SensorMath_DecodeAP3216C(registers, &decoded));
    TEST_ASSERT_EQUAL_UINT16(0U, decoded.ir_raw);
    TEST_ASSERT_EQUAL_UINT16(0U, decoded.als_counts);
    TEST_ASSERT_EQUAL_UINT16(0U, decoded.proximity_raw);
    TEST_ASSERT_EQUAL_UINT32(0U, decoded.lux_x100);
}

static void test_tilt_extreme_inputs_do_not_overflow(void)
{
    uint16_t tilt = 0U;
    TEST_ASSERT_EQUAL_UINT8(1U,
        SensorMath_TiltCentidegrees(32768, -32768, -32768, &tilt));
    TEST_ASSERT_TRUE(tilt <= 18000U);
    TEST_ASSERT_EQUAL_UINT8(1U,
        SensorMath_TiltCentidegrees(-32768, 32767, 32768, &tilt));
    TEST_ASSERT_TRUE(tilt <= 18000U);
}

static void test_movement_trigger_and_hysteresis_clear(void)
{
    SensorMath_MovementState state = {0};
    TEST_ASSERT_EQUAL_UINT8(0U, SensorMath_UpdateMovement(&state, 0, 0, 0));
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_UpdateMovement(&state, 150, 0, 0));
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_UpdateMovement(&state, 226, 0, 0));
    TEST_ASSERT_EQUAL_UINT8(0U, SensorMath_UpdateMovement(&state, 301, 0, 0));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tilt_reference_vectors);
    RUN_TEST(test_zero_vector_is_invalid);
    RUN_TEST(test_lux_range_one_upper_bound);
    RUN_TEST(test_ap3216c_distinct_channels_and_byte_order);
    RUN_TEST(test_ap3216c_overflow_marks_channels_invalid);
    RUN_TEST(test_ap3216c_maximum_channel_values);
    RUN_TEST(test_ap3216c_all_zero_registers);
    RUN_TEST(test_tilt_extreme_inputs_do_not_overflow);
    RUN_TEST(test_movement_trigger_and_hysteresis_clear);
    return UNITY_END();
}
