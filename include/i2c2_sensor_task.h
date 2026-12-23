#ifndef I2C2_SENSOR_TASK_H
#define I2C2_SENSOR_TASK_H

#include "FreeRTOS.h"
#include "i2c2_sensors.h"

typedef struct
{
    TickType_t timestamp;
    uint16_t tilt_cdeg;
    int32_t ax_mg;
    int32_t ay_mg;
    int32_t az_mg;
    uint8_t moved_since_record;
#if defined(NETWORK_TELEMETRY_ENABLED) && NETWORK_TELEMETRY_ENABLED
    uint8_t moving;
#endif
    uint32_t lux_x100;
    uint16_t proximity_raw;
    uint16_t ir_raw;
    Sensor2_Status icm_status;
    Sensor2_Status ap_status;
} I2C2SensorRecord;

void I2C2SensorTask(void *argument);
uint32_t I2C2Sensor_DroppedRecords(void);

#endif
