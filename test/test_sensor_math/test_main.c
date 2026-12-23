#include <unity.h>

#include "ap3216c_register_read.h"
#include "sensor_math.h"

void setUp(void) {}
void tearDown(void) {}

typedef struct
{
    uint8_t values[AP3216C_DATA_REGISTER_COUNT];
    uint8_t registers_seen[AP3216C_DATA_REGISTER_COUNT];
    uint8_t call_count;
    uint8_t fail_at;
} AP3216C_ReadFixture;

static int ReadAP3216CFixture(void *context, uint8_t reg, uint8_t *value)
{
    AP3216C_ReadFixture *fixture = (AP3216C_ReadFixture *)context;
    const uint8_t index =
        (uint8_t)(reg - AP3216C_DATA_REGISTER_START);
    if ((index >= AP3216C_DATA_REGISTER_COUNT) ||
        (fixture->call_count >= AP3216C_DATA_REGISTER_COUNT))
    {
        return -2;
    }

    fixture->registers_seen[fixture->call_count] = reg;
    if (fixture->call_count == fixture->fail_at)
    {
        ++fixture->call_count;
        return 3;
    }

    *value = fixture->values[index];
    ++fixture->call_count;
    return 0;
}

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

static void test_ap3216c_reads_each_data_register_individually(void)
{
    AP3216C_ReadFixture fixture = {
        .values = {0x01U, 0x01U, 0x0EU, 0x00U, 0x00U, 0x00U},
        .call_count = 0U,
        .fail_at = UINT8_MAX
    };
    uint8_t registers[AP3216C_DATA_REGISTER_COUNT] = {0U};
    TEST_ASSERT_EQUAL_INT(
        0, AP3216C_ReadDataRegisters(ReadAP3216CFixture, &fixture, registers));
    TEST_ASSERT_EQUAL_UINT8(AP3216C_DATA_REGISTER_COUNT, fixture.call_count);
    for (uint8_t index = 0U; index < AP3216C_DATA_REGISTER_COUNT; ++index)
    {
        TEST_ASSERT_EQUAL_UINT8(AP3216C_DATA_REGISTER_START + index,
                                fixture.registers_seen[index]);
        TEST_ASSERT_EQUAL_UINT8(fixture.values[index], registers[index]);
    }

    SensorMath_AP3216CData decoded = {0};
    TEST_ASSERT_EQUAL(SENSOR_MATH_AP3216C_OK,
                      SensorMath_DecodeAP3216C(registers, &decoded));
    TEST_ASSERT_EQUAL_UINT16(14U, decoded.als_counts);
    TEST_ASSERT_EQUAL_UINT32(504U, decoded.lux_x100);

    const uint8_t repeated_burst[AP3216C_DATA_REGISTER_COUNT] = {
        0x01U, 0x01U, 0x01U, 0x01U, 0x01U, 0x01U
    };
    TEST_ASSERT_EQUAL(SENSOR_MATH_AP3216C_OK,
                      SensorMath_DecodeAP3216C(repeated_burst, &decoded));
    TEST_ASSERT_EQUAL_UINT16(257U, decoded.als_counts);
    TEST_ASSERT_EQUAL_UINT32(9252U, decoded.lux_x100);
}

static void test_ap3216c_register_read_stops_on_bus_error(void)
{
    AP3216C_ReadFixture fixture = {
        .values = {0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U},
        .call_count = 0U,
        .fail_at = 2U
    };
    uint8_t registers[AP3216C_DATA_REGISTER_COUNT] = {0U};
    TEST_ASSERT_EQUAL_INT(
        3, AP3216C_ReadDataRegisters(ReadAP3216CFixture, &fixture, registers));
    TEST_ASSERT_EQUAL_UINT8(3U, fixture.call_count);
    TEST_ASSERT_EQUAL_UINT8(AP3216C_DATA_REGISTER_START + 2U,
                            fixture.registers_seen[2]);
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
    RUN_TEST(test_ap3216c_reads_each_data_register_individually);
    RUN_TEST(test_ap3216c_register_read_stops_on_bus_error);
    RUN_TEST(test_ap3216c_overflow_marks_channels_invalid);
    RUN_TEST(test_ap3216c_maximum_channel_values);
    RUN_TEST(test_ap3216c_all_zero_registers);
    RUN_TEST(test_tilt_extreme_inputs_do_not_overflow);
    RUN_TEST(test_movement_trigger_and_hysteresis_clear);
    return UNITY_END();
}
