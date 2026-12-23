#include "i2c2_sensor_task.h"

#include "app_tasks.h"
#include "i2c2_bus.h"
#include "sensor_math.h"
#include "task.h"

#include <stdio.h>

static volatile uint32_t dropped_records;

uint32_t I2C2Sensor_DroppedRecords(void)
{
    return dropped_records;
}

void I2C2SensorTask(void *argument)
{
    QueueHandle_t queue = (QueueHandle_t)argument;
    const TickType_t cycle_period = pdMS_TO_TICKS(100U);
    TickType_t last_wake = xTaskGetTickCount();
    uint8_t cycle = 0U;
    uint8_t moved_latched = 0U;
    uint8_t who_mismatch_logged = 0U;
    ICM20608_Device icm;
    AP3216C_Device ap;
    ICM20608_Reading imu = {0};
    AP3216C_Reading light = {0};
    SensorMath_MovementState movement = {0};
    Sensor2_Status icm_status = SENSOR2_INVALID;
    Sensor2_Status ap_status = SENSOR2_INVALID;

    I2C2_BusInit();
    ICM20608_DeviceInit(&icm);
    AP3216C_DeviceInit(&ap);

    for (;;)
    {
        if (icm.initialized == 0U)
        {
            icm_status = ICM20608_Initialize(&icm);
            if ((icm_status == SENSOR2_WHO_AM_I) &&
                (who_mismatch_logged == 0U))
            {
                char message[96];
                (void)snprintf(message, sizeof(message),
                               "ICM-20608 WHO_AM_I=0x%02X expected=0xAF",
                               (unsigned)ICM20608_WhoAmI(&icm));
                (void)App_LogMessage(message);
                who_mismatch_logged = 1U;
            }
        }
        if (icm.initialized != 0U)
        {
            icm_status = ICM20608_Read(&icm, &imu);
        }
        if (icm_status == SENSOR2_OK)
        {
            who_mismatch_logged = 0U;
            moved_latched |= SensorMath_UpdateMovement(&movement, imu.ax_mg,
                                                       imu.ay_mg, imu.az_mg);
        }

        ++cycle;
        if (cycle >= 5U)
        {
            cycle = 0U;
            if (ap.initialized == 0U)
            {
                ap_status = AP3216C_Initialize(&ap);
                /* Do not publish unconverted zeroes as a valid sensor sample. */
                if (ap_status == SENSOR2_OK)
                {
                    ap_status = SENSOR2_INVALID;
                }
            }
            else
            {
                ap_status = AP3216C_Read(&ap, &light);
            }

            I2C2SensorRecord record = {0};
            record.timestamp = xTaskGetTickCount();
            record.icm_status = icm_status;
            record.ap_status = ap_status;
            if (icm_status == SENSOR2_OK)
            {
                record.tilt_cdeg = imu.tilt_cdeg;
                record.ax_mg = imu.ax_mg;
                record.ay_mg = imu.ay_mg;
                record.az_mg = imu.az_mg;
            }
            if (ap_status == SENSOR2_OK)
            {
                record.lux_x100 = light.lux_x100;
                record.proximity_raw = light.proximity_raw;
            }
            if (ap_status == SENSOR2_OK)
            {
                record.ir_raw = light.ir_raw;
            }
            record.moved_since_record = moved_latched;
#if defined(NETWORK_TELEMETRY_ENABLED) && NETWORK_TELEMETRY_ENABLED
            record.moving = movement.moving;
#endif
            if (xQueueSend(queue, &record, 0U) == pdPASS)
            {
                moved_latched = 0U;
            }
            else
            {
                ++dropped_records;
            }
        }
        vTaskDelayUntil(&last_wake, cycle_period);
    }
}
