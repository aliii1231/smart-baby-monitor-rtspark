#include "app_tasks.h"
#include "audio_task.h"
#include "es8388.h"
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
#include "audio_wav.h"
#endif
#include "clock_config.h"
#include "aht21_frame.h"
#include "i2c2_bus.h"
#include "i2c2_sensor_task.h"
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

#ifndef AUDIO_DEBUG_CONTINUE_ON_VERIFY_MISMATCH
#define AUDIO_DEBUG_CONTINUE_ON_VERIFY_MISMATCH 0
#endif
#ifndef AUDIO_WAV_DUMP
#define AUDIO_WAV_DUMP 0
#endif

static QueueHandle_t log_queue;
static QueueHandle_t sensor_queue;
static QueueHandle_t i2c2_sensor_queue;
static QueueHandle_t audio_stats_queue;
static QueueHandle_t audio_verify_queue;
#if AUDIO_WAV_DUMP
static QueueHandle_t audio_wav_queue;
#endif
static AudioTaskContext audio_task_context;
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

static void LogI2C2SensorRecord(const I2C2SensorRecord *record)
{
    const uint32_t uptime_ms = (uint32_t)(((uint64_t)record->timestamp * 1000U) /
                                          configTICK_RATE_HZ);
    char imu_fields[80];
    char light_fields[48];
    char ir_field[20];
    if (record->icm_status == SENSOR2_OK)
    {
        (void)snprintf(imu_fields, sizeof(imu_fields),
                       "tilt=%lu.%02lu deg a=%ld/%ld/%ld mg",
                       (unsigned long)(record->tilt_cdeg / 100U),
                       (unsigned long)(record->tilt_cdeg % 100U),
                       (long)record->ax_mg, (long)record->ay_mg,
                       (long)record->az_mg);
    }
    else
    {
        (void)snprintf(imu_fields, sizeof(imu_fields), "tilt=-- a=--/--/-- mg");
    }
    if (record->ap_status == SENSOR2_OK)
    {
        (void)snprintf(light_fields, sizeof(light_fields),
                       "lux=%lu.%02lu prox=%u",
                       (unsigned long)(record->lux_x100 / 100U),
                       (unsigned long)(record->lux_x100 % 100U),
                       (unsigned)record->proximity_raw);
    }
    else
    {
        (void)snprintf(light_fields, sizeof(light_fields), "lux/prox=--");
    }
    if (record->ap_status == SENSOR2_OK)
    {
        (void)snprintf(ir_field, sizeof(ir_field), "ir=%u",
                       (unsigned)record->ir_raw);
    }
    else
    {
        (void)snprintf(ir_field, sizeof(ir_field), "ir=--");
    }
    USART1_Log("I2C2 t=%lu ms %s moved_board=%u %s %s ICM=%s AP=%s dropped=%lu",
               (unsigned long)uptime_ms, imu_fields,
               (unsigned)record->moved_since_record, light_fields, ir_field,
               Sensor2_StatusName(record->icm_status),
               Sensor2_StatusName(record->ap_status),
               (unsigned long)I2C2Sensor_DroppedRecords());
}

static void LogAudioStats(const AudioStatsRecord *record)
{
    if (record->state == AUDIO_STATE_WARNING)
    {
        USART1_Log("Audio state=WARNING verify_mismatches=%u DMA half=%lu full=%lu overrun=%lu Fs=%lu.%03lu Hz L=%d..%d R=%d..%d feature_dc=%ld peak=%lu rms=%lu clips=%lu heap=%lu/%lu B stack=%lu words",
                   (unsigned)record->verify_mismatches,
                   (unsigned long)record->half_callbacks,
                   (unsigned long)record->full_callbacks,
                   (unsigned long)record->overruns,
                   (unsigned long)(record->sample_rate_millihz / 1000U),
                   (unsigned long)(record->sample_rate_millihz % 1000U),
                   (int)record->left_min, (int)record->left_max,
                   (int)record->right_min, (int)record->right_max,
                   (long)record->left_dc_mean,
                   (unsigned long)record->left_peak,
                   (unsigned long)record->left_rms,
                   (unsigned long)record->left_clip_count,
                   (unsigned long)record->heap_free,
                   (unsigned long)record->heap_min,
                   (unsigned long)record->stack_high_water);
    }
    else if (record->state == AUDIO_STATE_FAULT)
    {
        USART1_Log("Audio state=%s reg=0x%02X expected=0x%02X actual=0x%02X DMA half=%lu full=%lu overrun=%lu Fs=%lu.%03lu Hz L=%d..%d R=%d..%d feature_dc=%ld peak=%lu rms=%lu clips=%lu heap=%lu/%lu B stack=%lu words",
                   AudioStateName(record->state), (unsigned)record->fault_reg,
                   (unsigned)record->fault_expected,
                   (unsigned)record->fault_actual,
                   (unsigned long)record->half_callbacks,
                   (unsigned long)record->full_callbacks,
                   (unsigned long)record->overruns,
                   (unsigned long)(record->sample_rate_millihz / 1000U),
                   (unsigned long)(record->sample_rate_millihz % 1000U),
                   (int)record->left_min, (int)record->left_max,
                   (int)record->right_min, (int)record->right_max,
                   (long)record->left_dc_mean,
                   (unsigned long)record->left_peak,
                   (unsigned long)record->left_rms,
                   (unsigned long)record->left_clip_count,
                   (unsigned long)record->heap_free,
                   (unsigned long)record->heap_min,
                   (unsigned long)record->stack_high_water);
    }
    else
    {
        USART1_Log("Audio state=%s DMA half=%lu full=%lu overrun=%lu Fs=%lu.%03lu Hz L=%d..%d R=%d..%d feature_dc=%ld peak=%lu rms=%lu clips=%lu heap=%lu/%lu B stack=%lu words",
                   AudioStateName(record->state),
                   (unsigned long)record->half_callbacks,
                   (unsigned long)record->full_callbacks,
                   (unsigned long)record->overruns,
                   (unsigned long)(record->sample_rate_millihz / 1000U),
                   (unsigned long)(record->sample_rate_millihz % 1000U),
                   (int)record->left_min, (int)record->left_max,
                   (int)record->right_min, (int)record->right_max,
                   (long)record->left_dc_mean,
                   (unsigned long)record->left_peak,
                   (unsigned long)record->left_rms,
                   (unsigned long)record->left_clip_count,
                   (unsigned long)record->heap_free,
                   (unsigned long)record->heap_min,
                   (unsigned long)record->stack_high_water);
    }
}

static void LogES8388Verification(const ES8388_VerificationReport *report)
{
    USART1_Log("ES8388 register verify table: reg written read mask match");
    for (uint8_t i = 0U; i < report->count; ++i)
    {
        const ES8388_VerificationRow *row = &report->rows[i];
        USART1_Log("ES8388 0x%02X 0x%02X 0x%02X 0x%02X %s%s",
                   (unsigned)row->reg, (unsigned)row->written,
                   (unsigned)row->read_back, (unsigned)row->compare_mask,
                   (row->match != 0U) ? "yes" : "no",
                   (row->bus_status == I2C2_BUS_OK) ? "" : " (I2C error)");
    }

    if ((report->mismatch_count != 0U) || (report->io_error_count != 0U))
    {
#if AUDIO_DEBUG_CONTINUE_ON_VERIFY_MISMATCH
        if ((report->mismatch_count != 0U) &&
            (report->io_error_count == 0U))
        {
            USART1_Log("WARNING: ES8388 readback mismatch; debug mode continues capture");
        }
        else
        {
            USART1_Log("AUDIO_FAULT: ES8388 I2C read/write error count=%u",
                       (unsigned)report->io_error_count);
        }
#else
        USART1_Log("AUDIO_FAULT: ES8388 verification mismatches=%u I2C errors=%u",
                   (unsigned)report->mismatch_count,
                   (unsigned)report->io_error_count);
#endif
    }
}

#if AUDIO_WAV_DUMP
static void LogWavClip(const AudioWavClip *clip)
{
    if (USART1_SendWavPcm16Mono(clip->samples, clip->sample_count) == 0U)
    {
        USART1_Log("WAV transfer failed");
    }
    AudioWav_Release();
}
#endif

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

#if AUDIO_WAV_DUMP
        AudioWavClip wav_clip;
        if (xQueueReceive(audio_wav_queue, &wav_clip, 0U) == pdPASS)
        {
            /* This log task owns USART1 for the full framed binary transfer. */
            LogWavClip(&wav_clip);
        }
#endif

        while (xQueueReceive(log_queue, queued_message, 0U) == pdPASS)
        {
            USART1_Log("%s", queued_message);
        }
        SensorRecord sensor_record;
        while (xQueueReceive(sensor_queue, &sensor_record, 0U) == pdPASS)
        {
            LogSensorRecord(&sensor_record);
        }
        I2C2SensorRecord i2c2_record;
        while (xQueueReceive(i2c2_sensor_queue, &i2c2_record, 0U) == pdPASS)
        {
            LogI2C2SensorRecord(&i2c2_record);
        }
        ES8388_VerificationReport verify_report;
        while (xQueueReceive(audio_verify_queue, &verify_report, 0U) == pdPASS)
        {
            LogES8388Verification(&verify_report);
        }
        AudioStatsRecord audio_record;
        while (xQueueReceive(audio_stats_queue, &audio_record, 0U) == pdPASS)
        {
            LogAudioStats(&audio_record);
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
    I2C2_BusInit();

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
    i2c2_sensor_queue = xQueueCreate(8U, sizeof(I2C2SensorRecord));
    if (i2c2_sensor_queue == NULL)
    {
        USART1_Log("I2C2 sensor queue creation failed");
        Error_Handler();
    }
    audio_stats_queue = xQueueCreate(4U, sizeof(AudioStatsRecord));
    if (audio_stats_queue == NULL)
    {
        Error_Handler();
    }
    audio_verify_queue = xQueueCreate(1U, sizeof(ES8388_VerificationReport));
    if (audio_verify_queue == NULL)
    {
        Error_Handler();
    }
    audio_task_context.stats_queue = audio_stats_queue;
    audio_task_context.verify_queue = audio_verify_queue;
#if AUDIO_WAV_DUMP
    audio_wav_queue = xQueueCreate(1U, sizeof(AudioWavClip));
    if (audio_wav_queue == NULL)
    {
        Error_Handler();
    }
    audio_task_context.wav_queue = audio_wav_queue;
#endif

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
    if (xTaskCreate(I2C2SensorTask, "I2C2Sensor", 384U,
                    i2c2_sensor_queue, 1U, NULL) != pdPASS)
    {
        Error_Handler();
    }
    if (xTaskCreate(AudioTask, "Audio", 512U, &audio_task_context, 3U,
                    NULL) != pdPASS)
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
