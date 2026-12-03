#ifndef SENSOR_MATH_H
#define SENSOR_MATH_H

#include <stdint.h>

typedef struct
{
    int32_t previous_x_mg;
    int32_t previous_y_mg;
    int32_t previous_z_mg;
    uint8_t has_previous;
    uint8_t moving;
} SensorMath_MovementState;

/* Angle between gravity and +Z, in centidegrees; rejects a zero vector. */
uint8_t SensorMath_TiltCentidegrees(int32_t ax_mg, int32_t ay_mg,
                                   int32_t az_mg, uint16_t *tilt_cdeg);
/* AP3216C ALS range 1: 0.36 lux/count, returned in lux x100. */
uint32_t SensorMath_LuxX100(uint16_t als_counts);
/* BOARD motion only. 150 mg trigger / 75 mg clear hysteresis. */
uint8_t SensorMath_UpdateMovement(SensorMath_MovementState *state,
                                 int32_t ax_mg, int32_t ay_mg,
                                 int32_t az_mg);

#endif
