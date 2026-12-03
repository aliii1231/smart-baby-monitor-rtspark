#ifndef SENSOR_TASK_H
#define SENSOR_TASK_H

#include "FreeRTOS.h"
#include "queue.h"

#include <stdint.h>

typedef enum
{
    SENSOR_STATUS_OK = 0,
    SENSOR_STATUS_CRC_ERROR,
    SENSOR_STATUS_BUSY,
    SENSOR_STATUS_NACK,
    SENSOR_STATUS_TIMEOUT,
    SENSOR_STATUS_SENSOR_FAULT
} SensorRecordStatus;

typedef struct
{
    TickType_t timestamp_ticks;
    int32_t temperature_x100;
    uint16_t humidity_x100;
    SensorRecordStatus status;
    uint32_t consecutive_failures;
    TickType_t ticks_since_last_good;
} SensorRecord;

void AHT21_SensorTask(void *queue_handle);
uint32_t AHT21_SensorDroppedRecords(void);
const char *SensorRecordStatusName(SensorRecordStatus status);

#endif /* SENSOR_TASK_H */
