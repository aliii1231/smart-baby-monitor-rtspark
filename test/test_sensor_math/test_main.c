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
 * - Motion test vectors use Euclidean deltas of 200 mg (trigger), 100 mg
 *   (remain active in the hysteresis band), then 50 mg (clear), against
 *   documented software thresholds 150/75 mg.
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
}

static void test_movement_trigger_and_hysteresis_clear(void)
{
    SensorMath_MovementState state = {0};
    TEST_ASSERT_EQUAL_UINT8(0U, SensorMath_UpdateMovement(&state, 0, 0, 1000));
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_UpdateMovement(&state, 200, 0, 1000));
    TEST_ASSERT_EQUAL_UINT8(1U, SensorMath_UpdateMovement(&state, 300, 0, 1000));
    TEST_ASSERT_EQUAL_UINT8(0U, SensorMath_UpdateMovement(&state, 350, 0, 1000));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tilt_reference_vectors);
    RUN_TEST(test_zero_vector_is_invalid);
    RUN_TEST(test_lux_range_one_upper_bound);
    RUN_TEST(test_movement_trigger_and_hysteresis_clear);
    return UNITY_END();
}
