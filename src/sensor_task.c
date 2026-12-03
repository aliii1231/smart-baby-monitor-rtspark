#include "sensor_task.h"

#include "aht21.h"
#include "task.h"

#define SENSOR_ATTEMPTS_PER_CYCLE 3U
#define SENSOR_RETRY_DELAY_MS 50U
#define SENSOR_PERIOD_MS 2000U
#define SENSOR_FAULT_RETRY_MS 10000U

static volatile uint32_t dropped_records;

static TickType_t TicksSince(TickType_t now, TickType_t then)
{
    return (TickType_t)(now - then);
}

static SensorRecordStatus ToRecordStatus(AHT21_Status status)
{
    switch (status)
    {
    case AHT21_CRC_ERROR:
        return SENSOR_STATUS_CRC_ERROR;
    case AHT21_BUSY:
        return SENSOR_STATUS_BUSY;
    case AHT21_NACK:
        return SENSOR_STATUS_NACK;
    case AHT21_TIMEOUT:
    case AHT21_BUS_ERROR:
        return SENSOR_STATUS_TIMEOUT;
    case AHT21_OK:
    case AHT21_INVALID_STATE:
    default:
        return SENSOR_STATUS_SENSOR_FAULT;
    }
}

static void SendRecord(QueueHandle_t queue, TickType_t timestamp,
                       int32_t temperature_x100, uint16_t humidity_x100,
                       SensorRecordStatus status, uint32_t failures,
                       TickType_t last_good)
{
    SensorRecord record;
    record.timestamp_ticks = timestamp;
    record.temperature_x100 = temperature_x100;
    record.humidity_x100 = humidity_x100;
    record.status = status;
    record.consecutive_failures = failures;
    record.ticks_since_last_good = TicksSince(timestamp, last_good);
    if (xQueueSend(queue, &record, 0U) != pdPASS)
    {
        ++dropped_records;
    }
}

void AHT21_SensorTask(void *queue_handle)
{
    QueueHandle_t queue = (QueueHandle_t)queue_handle;
    AHT21_Device device;
    AHT21_DeviceInit(&device);

    TickType_t last_wake = xTaskGetTickCount();
    TickType_t last_good = last_wake;
    uint32_t consecutive_failures = 0U;
    uint8_t first_cycle = 1U;
    uint8_t sensor_fault = 0U;

    for (;;)
    {
        if (first_cycle == 0U)
        {
            const TickType_t period = sensor_fault != 0U
                                          ? pdMS_TO_TICKS(SENSOR_FAULT_RETRY_MS)
                                          : pdMS_TO_TICKS(SENSOR_PERIOD_MS);
            vTaskDelayUntil(&last_wake, period);
        }
        first_cycle = 0U;

        AHT21_Status status = AHT21_INVALID_STATE;
        AHT21_Reading reading = {0};
        uint8_t succeeded = 0U;
        for (uint8_t attempt = 0U; attempt < SENSOR_ATTEMPTS_PER_CYCLE; ++attempt)
        {
            if (device.initialized == 0U)
            {
                status = AHT21_Initialize(&device);
            }
            else
            {
                status = AHT21_OK;
            }
            if (status == AHT21_OK)
            {
                status = AHT21_Read(&device, &reading);
            }

            if (status == AHT21_OK)
            {
                succeeded = 1U;
                break;
            }

            ++consecutive_failures;
            const TickType_t failed_at = xTaskGetTickCount();
            SendRecord(queue, failed_at, 0, 0U, ToRecordStatus(status),
                       consecutive_failures, last_good);
            if (attempt + 1U < SENSOR_ATTEMPTS_PER_CYCLE)
            {
                vTaskDelay(pdMS_TO_TICKS(SENSOR_RETRY_DELAY_MS));
            }
        }

        const TickType_t now = xTaskGetTickCount();
        if (succeeded != 0U)
        {
            consecutive_failures = 0U;
            last_good = now;
            sensor_fault = 0U;
            SendRecord(queue, now, reading.temperature_x100,
                       reading.humidity_x100, SENSOR_STATUS_OK,
                       consecutive_failures, last_good);
        }
        else
        {
            device.initialized = 0U;
            sensor_fault = 1U;
            SendRecord(queue, now, 0, 0U, SENSOR_STATUS_SENSOR_FAULT,
                       consecutive_failures, last_good);
            last_wake = now;
        }
    }
}

uint32_t AHT21_SensorDroppedRecords(void)
{
    return dropped_records;
}

const char *SensorRecordStatusName(SensorRecordStatus status)
{
    switch (status)
    {
    case SENSOR_STATUS_OK:
        return "OK";
    case SENSOR_STATUS_CRC_ERROR:
        return "CRC_ERROR";
    case SENSOR_STATUS_BUSY:
        return "BUSY";
    case SENSOR_STATUS_NACK:
        return "NACK";
    case SENSOR_STATUS_TIMEOUT:
        return "TIMEOUT";
    case SENSOR_STATUS_SENSOR_FAULT:
    default:
        return "SENSOR_FAULT";
    }
}
