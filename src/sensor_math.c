#include "sensor_math.h"

#include <stddef.h>

/* Lite-On AP3216C Rev0.86 datasheet, ALS range table (pp. 5, 18):
 * range 1 = 0.36 lux/count, so the x100 integer coefficient is 36. */
#define SENSOR_MATH_LUX_X100_PER_COUNT 36U
#define MOVED_ON_DELTA_MG              150U
#define MOVED_OFF_DELTA_MG             75U

static uint64_t IntegerSqrt(uint64_t value)
{
    uint64_t result = 0U;
    uint64_t bit = (uint64_t)1U << 62U;
    while (bit > value)
    {
        bit >>= 2U;
    }
    while (bit != 0U)
    {
        if (value >= result + bit)
        {
            value -= result + bit;
            result = (result >> 1U) + bit;
        }
        else
        {
            result >>= 1U;
        }
        bit >>= 2U;
    }
    return result;
}

static uint16_t Atan2Centidegrees(uint64_t y_value, uint64_t x_value)
{
    /* CORDIC vectoring constants: atan(2^-i), rounded to 0.01 degrees. */
    static const int16_t atan_cdeg[] = {
        4500, 2657, 1404, 713, 358, 179, 90, 45,
        22, 11, 6, 3, 1, 1, 0, 0
    };
    int64_t x = (int64_t)(x_value << 16U);
    int64_t y = (int64_t)(y_value << 16U);
    int32_t angle = 0;
    for (uint8_t i = 0U; i < (uint8_t)(sizeof(atan_cdeg) / sizeof(atan_cdeg[0])); ++i)
    {
        const int64_t old_x = x;
        if (y > 0)
        {
            x += y >> i;
            y -= old_x >> i;
            angle += atan_cdeg[i];
        }
        else if (y < 0)
        {
            x -= y >> i;
            y += old_x >> i;
            angle -= atan_cdeg[i];
        }
    }
    if (angle < 0) angle = 0;
    if (angle > 9000) angle = 9000;
    return (uint16_t)angle;
}

uint8_t SensorMath_TiltCentidegrees(int32_t ax_mg, int32_t ay_mg,
                                   int32_t az_mg, uint16_t *tilt_cdeg)
{
    if (tilt_cdeg == NULL)
    {
        return 0U;
    }
    const uint64_t x = (uint64_t)((int64_t)ax_mg * ax_mg) +
                       (uint64_t)((int64_t)ay_mg * ay_mg);
    const uint64_t y = IntegerSqrt(x);
    const uint64_t z = (uint64_t)((az_mg < 0) ? -(int64_t)az_mg : az_mg);
    if ((x == 0U) && (z == 0U))
    {
        return 0U;
    }
    const uint16_t acute = Atan2Centidegrees(y, z);
    *tilt_cdeg = (az_mg < 0) ? (uint16_t)(18000U - acute) : acute;
    return 1U;
}

uint32_t SensorMath_LuxX100(uint16_t als_counts)
{
    return (uint32_t)als_counts * SENSOR_MATH_LUX_X100_PER_COUNT;
}

SensorMath_AP3216CStatus SensorMath_DecodeAP3216C(
    const uint8_t registers[6], SensorMath_AP3216CData *decoded)
{
    if ((registers == NULL) || (decoded == NULL))
    {
        return SENSOR_MATH_AP3216C_INVALID_ARGUMENT;
    }

    /* AP3216C Rev0.86: IR 10-bit = (0x0B << 2) | (0x0A & 0x03). */
    decoded->ir_raw = (uint16_t)(((uint16_t)registers[1] << 2U) |
                                 (registers[0] & 0x03U));
    /* ALS 16-bit is little-endian across 0x0C (low), 0x0D (high). */
    decoded->als_counts = (uint16_t)registers[2] |
                          ((uint16_t)registers[3] << 8U);
    /* PS 10-bit = ((0x0F & 0x3F) << 4) | (0x0E & 0x0F). */
    decoded->proximity_raw = (uint16_t)(((uint16_t)(registers[5] & 0x3FU) << 4U) |
                                        (registers[4] & 0x0FU));
    decoded->lux_x100 = SensorMath_LuxX100(decoded->als_counts);

    /* IR_OF is repeated at 0x0A[7], 0x0E[6], and 0x0F[6]. */
    const uint8_t overflow = (uint8_t)(((registers[0] & 0x80U) != 0U) ||
                                       ((registers[4] & 0x40U) != 0U) ||
                                       ((registers[5] & 0x40U) != 0U));
    decoded->ir_valid = (overflow == 0U) ? 1U : 0U;
    decoded->als_valid = decoded->ir_valid;
    decoded->proximity_valid = decoded->ir_valid;
    return (overflow == 0U) ? SENSOR_MATH_AP3216C_OK :
                              SENSOR_MATH_AP3216C_IR_OVERFLOW;
}

uint8_t SensorMath_UpdateMovement(SensorMath_MovementState *state,
                                 int32_t ax_mg, int32_t ay_mg,
                                 int32_t az_mg)
{
    if (state == NULL)
    {
        return 0U;
    }
    if (state->has_previous == 0U)
    {
        state->has_previous = 1U;
        state->previous_x_mg = ax_mg;
        state->previous_y_mg = ay_mg;
        state->previous_z_mg = az_mg;
        return state->moving;
    }
    const int64_t dx = (int64_t)ax_mg - state->previous_x_mg;
    const int64_t dy = (int64_t)ay_mg - state->previous_y_mg;
    const int64_t dz = (int64_t)az_mg - state->previous_z_mg;
    const uint64_t delta_sq = (uint64_t)(dx * dx) + (uint64_t)(dy * dy) +
                              (uint64_t)(dz * dz);
    const uint32_t threshold = (state->moving != 0U) ? MOVED_OFF_DELTA_MG :
                                                       MOVED_ON_DELTA_MG;
    if ((state->moving == 0U) &&
        (delta_sq >= ((uint64_t)threshold * threshold)))
    {
        state->moving = 1U;
    }
    else if ((state->moving != 0U) &&
             (delta_sq <= ((uint64_t)threshold * threshold)))
    {
        state->moving = 0U;
    }
    state->previous_x_mg = ax_mg;
    state->previous_y_mg = ay_mg;
    state->previous_z_mg = az_mg;
    return state->moving;
}
