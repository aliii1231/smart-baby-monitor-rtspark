#include "app_tasks.h"
#include "clock_config.h"
#include "aht21_frame.h"
#include "stm32f4xx_hal.h"
#include "sensor_task.h"
#include "swi2c.h"
#include "usart1_log.h"

#include <stdio.h>
#include <string.h>

#define LED_TASK_STACK_WORDS  256U
#define LOG_TASK_STACK_WORDS  512U
#define LOG_QUEUE_LENGTH      8U
#define LOG_MESSAGE_LENGTH    128U

static QueueHandle_t log_queue;
static QueueHandle_t sensor_queue;
static TaskHandle_t led_task_handle;
static TaskHandle_t log_task_handle;
static char reset_cause[LOG_MESSAGE_LENGTH] = "unknown";

static void LogSensorRecord(const SensorRecord *record)
{
        char temperature[20];
    char message[LOG_MESSAGE_LENGTH];
    const uint64_t age_ms =
        ((uint64_t)record->ticks_since_last_good * 1000U) / configTICK_RATE_HZ;

    if (record->status == SENSOR_STATUS_OK)
    {
        (void)AHT21_FormatTemperature(record->temperature_x100,
                                      temperature, sizeof(temperature));
        (void)snprintf(message, sizeof(message),
                       "AHT21 T=%s C RH=%lu.%02lu %% status=%s age=%lu ms fails=%lu dropped=%lu",
                       temperature,
                       (unsigned long)(record->humidity_x100 / 100U),
                       (unsigned long)(record->humidity_x100 % 100U),
                       SensorRecordStatusName(record->status),
                       (unsigned long)age_ms,
                       (unsigned long)record->consecutive_failures,
                       (unsigned long)AHT21_SensorDroppedRecords());
    }
    else
    {
        (void)snprintf(message, sizeof(message),
                       "AHT21 T=-- C RH=-- %% status=%s age=%lu ms fails=%lu dropped=%lu",
                       SensorRecordStatusName(record->status),
                       (unsigned long)age_ms,
                       (unsigned long)record->consecutive_failures,
                       (unsigned long)AHT21_SensorDroppedRecords());
    }
    (void)App_LogMessage(message);
}

void AppTasks_SetResetCause(const char *cause)
{
    if (cause == NULL)
    {
        cause = "unknown";
    }
    (void)strncpy(reset_cause, cause, sizeof(reset_cause) - 1U);
    reset_cause[sizeof(reset_cause) - 1U] = '\0';
}

void App_LogSetMutex(SemaphoreHandle_t mutex)
{
    USART1_Log_SetMutex(mutex);
}

BaseType_t App_LogMessage(const char *message)
{
    char queued_message[LOG_MESSAGE_LENGTH] = {0};
    if ((log_queue == NULL) || (message == NULL))
    {
        return pdFAIL;
    }

    (void)strncpy(queued_message, message, sizeof(queued_message) - 1U);
    return xQueueSend(log_queue, queued_message, 0U);
}

static void LedTask(void *argument)
{
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t interval = pdMS_TO_TICKS(500U);

    (void)App_LogMessage("LED task started");
    for (;;)
    {
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_12, GPIO_PIN_RESET);
        vTaskDelayUntil(&last_wake, interval);
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_12, GPIO_PIN_SET);
        vTaskDelayUntil(&last_wake, interval);
    }
}

static void LogTask(void *argument)
{
    (void)argument;
    TickType_t last_wake = xTaskGetTickCount();
    char queued_message[LOG_MESSAGE_LENGTH];

    for (;;)
    {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000U));

        while (xQueueReceive(log_queue, queued_message, 0U) == pdPASS)
        {
            USART1_Log("%s", queued_message);
        }
        SensorRecord sensor_record;
        while (xQueueReceive(sensor_queue, &sensor_record, 0U) == pdPASS)
        {
            LogSensorRecord(&sensor_record);
        }

        const TickType_t uptime_ticks = xTaskGetTickCount();
        const UBaseType_t led_stack_watermark =
            uxTaskGetStackHighWaterMark(led_task_handle);
        const UBaseType_t log_stack_watermark =
            uxTaskGetStackHighWaterMark(log_task_handle);

        USART1_Log("uptime=%lu ticks (%lu s) | heap free=%lu B | heap min=%lu B | stack HWM LED=%lu words log=%lu words | reset=%s",
                   (unsigned long)uptime_ticks,
                   (unsigned long)(uptime_ticks / configTICK_RATE_HZ),
                   (unsigned long)xPortGetFreeHeapSize(),
                   (unsigned long)xPortGetMinimumEverFreeHeapSize(),
                   (unsigned long)led_stack_watermark,
                   (unsigned long)log_stack_watermark,
                   reset_cause);
    }
}

void AppTasks_Start(void)
{
    Swi2c_Init();

    SemaphoreHandle_t log_mutex = xSemaphoreCreateMutex();
    if (log_mutex == NULL)
    {
        USART1_Log("FreeRTOS log mutex creation failed");
        Error_Handler();
    }
    App_LogSetMutex(log_mutex);

    log_queue = xQueueCreate(LOG_QUEUE_LENGTH, LOG_MESSAGE_LENGTH);
    if (log_queue == NULL)
    {
        USART1_Log("FreeRTOS log queue creation failed");
        Error_Handler();
    }
    sensor_queue = xQueueCreate(8U, sizeof(SensorRecord));
    if (sensor_queue == NULL)
    {
        USART1_Log("FreeRTOS sensor queue creation failed");
        Error_Handler();
    }

    if (xTaskCreate(LedTask, "LED", LED_TASK_STACK_WORDS, NULL, 2U,
                    &led_task_handle) != pdPASS)
    {
        Error_Handler();
    }
    if (xTaskCreate(LogTask, "Log", LOG_TASK_STACK_WORDS, NULL, 1U,
                    &log_task_handle) != pdPASS)
    {
        Error_Handler();
    }
    /* AHT21 retries 3 total attempts per cycle, about 50 ms apart. */
    if (xTaskCreate(AHT21_SensorTask, "AHT21", 256U, sensor_queue, 1U, NULL) != pdPASS)
    {
        Error_Handler();
    }

    vTaskStartScheduler();
    Error_Handler();
}

void vApplicationStackOverflowHook(TaskHandle_t task, char *task_name)
{
    (void)task;
    USART1_Log("FreeRTOS stack overflow: %s",
               (task_name != NULL) ? task_name : "unknown");
    __disable_irq();
    for (;;)
    {
    }
}

void vApplicationMallocFailedHook(void)
{
    USART1_Log("malloc failed");
    __disable_irq();
    for (;;)
    {
    }
}
