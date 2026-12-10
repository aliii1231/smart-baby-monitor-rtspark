#include "app_tasks.h"
#include "app_event_buffer.h"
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
static AudioTaskContext audio_task_context;
static TaskHandle_t led_task_handle;
static TaskHandle_t log_task_handle;
static TaskHandle_t aht21_task_handle;
static TaskHandle_t i2c2_sensor_task_handle;
static TaskHandle_t audio_task_handle;
static AppEventBuffer app_event_buffer;
static volatile uint32_t log_messages_dropped;
static uint32_t max_aht_queue_latency_ticks;
static uint32_t max_i2c2_queue_latency_ticks;
static uint32_t max_audio_queue_latency_ticks;
static uint32_t max_event_residence_ticks;
static char reset_cause[LOG_MESSAGE_LENGTH] = "unknown";
static uint8_t previous_aht_status;
static uint8_t previous_icm_status;
static uint8_t previous_ap_status;
static uint8_t previous_audio_state;
static uint8_t seen_aht_status;
static uint8_t seen_icm_status;
static uint8_t seen_ap_status;
static uint8_t seen_audio_state;
static uint32_t previous_audio_overruns;

static void UpdateMaxLatency(uint32_t *maximum, uint32_t timestamp_ticks)
{
    const uint32_t now = (uint32_t)xTaskGetTickCount();
    const uint32_t latency = now - timestamp_ticks;
    if (latency > *maximum)
        *maximum = latency;
}

static void LogSensorRecord(const SensorRecord *record)
{
        char temperature[20];
    char message[LOG_MESSAGE_LENGTH];
    const uint64_t age_ms =
        ((uint64_t)record->ticks_since_last_good * 1000U) / configTICK_RATE_HZ;
    UpdateMaxLatency(&max_aht_queue_latency_ticks,
                     (uint32_t)record->timestamp_ticks);

    if (seen_aht_status == 0U || previous_aht_status != (uint8_t)record->status)
    {
        AppTasks_RecordEvent(APP_EVENT_AHT21_STATUS, (int32_t)record->status);
        previous_aht_status = (uint8_t)record->status;
        seen_aht_status = 1U;
    }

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
    UpdateMaxLatency(&max_i2c2_queue_latency_ticks,
                     (uint32_t)record->timestamp);
    if (seen_icm_status == 0U ||
        previous_icm_status != (uint8_t)record->icm_status)
    {
        AppTasks_RecordEvent(APP_EVENT_ICM20608_STATUS,
                             (int32_t)record->icm_status);
        previous_icm_status = (uint8_t)record->icm_status;
        seen_icm_status = 1U;
    }
    if (seen_ap_status == 0U ||
        previous_ap_status != (uint8_t)record->ap_status)
    {
        AppTasks_RecordEvent(APP_EVENT_AP3216C_STATUS,
                             (int32_t)record->ap_status);
        previous_ap_status = (uint8_t)record->ap_status;
        seen_ap_status = 1U;
    }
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
    UpdateMaxLatency(&max_audio_queue_latency_ticks,
                     (uint32_t)record->timestamp_ticks);
    if (seen_audio_state == 0U || previous_audio_state != (uint8_t)record->state)
    {
        AppTasks_RecordEvent(APP_EVENT_AUDIO_STATE, (int32_t)record->state);
        previous_audio_state = (uint8_t)record->state;
        seen_audio_state = 1U;
    }
    if (record->overruns != previous_audio_overruns)
    {
        const uint32_t delta = record->overruns - previous_audio_overruns;
        AppTasks_RecordEvent(APP_EVENT_AUDIO_OVERRUN, (int32_t)delta);
        previous_audio_overruns = record->overruns;
    }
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
static uint8_t SendAudioRecord(AudioStreamRecordType type,
                               uint16_t sequence,
                               uint16_t sample_count,
                               const int16_t *samples,
                               AudioStreamAbortReason abort_reason)
{
    const AudioStreamFrame frame = {
        .type = type,
        .sequence = sequence,
        .sample_count = sample_count,
        .samples = samples,
        .abort_reason = abort_reason
    };
    return USART1_SendAudioStreamFrame(&frame);
}

static void LogAudioStream(uint8_t *begin_sent, uint16_t *sent_sequence)
{
    AudioWavStatus status;
    AudioWav_GetStatus(&status);
    if (status.state == AUDIO_STREAM_STATE_IDLE)
    {
        *begin_sent = 0U;
        *sent_sequence = 0U;
        return;
    }

    if (*begin_sent == 0U)
    {
        if (SendAudioRecord(AUDIO_STREAM_RECORD_BEGIN, 0U, 0U, NULL,
                            AUDIO_STREAM_ABORT_NONE) == 0U)
        {
            AudioWav_Abort(AUDIO_STREAM_ABORT_SERIAL_ERROR);
            AudioWav_DiscardQueuedBlocks();
            AudioWav_Release();
            *begin_sent = 0U;
            *sent_sequence = 0U;
            USART1_Log("Audio stream failed: BEGIN transmit error");
            return;
        }
        *begin_sent = 1U;
    }

    uint8_t transmit_failed = 0U;
    const AudioStreamBlock *block = NULL;
    while (AudioWav_PeekBlock(&block) == AUDIO_STREAM_QUEUE_OK)
    {
        AudioWav_GetStatus(&status);
        if (status.state == AUDIO_STREAM_STATE_ABORTED)
        {
            break;
        }
        if ((block->sequence != *sent_sequence) ||
            (block->sample_count != AUDIO_STREAM_BLOCK_SAMPLES))
        {
            AudioWav_Abort(AUDIO_STREAM_ABORT_TRANSMIT_SEQUENCE);
            break;
        }
        if (SendAudioRecord(AUDIO_STREAM_RECORD_BLOCK, block->sequence,
                            block->sample_count, block->samples,
                            AUDIO_STREAM_ABORT_NONE) == 0U)
        {
            AudioWav_Abort(AUDIO_STREAM_ABORT_SERIAL_ERROR);
            transmit_failed = 1U;
            (void)AudioWav_ReleaseBlock();
            break;
        }
        (void)AudioWav_ReleaseBlock();
        ++(*sent_sequence);
    }

    AudioWav_GetStatus(&status);
    if ((transmit_failed != 0U) ||
        (status.state == AUDIO_STREAM_STATE_ABORTED))
    {
        const AudioStreamAbortReason reason =
            (transmit_failed != 0U) ?
            AUDIO_STREAM_ABORT_SERIAL_ERROR : status.abort_reason;
        AudioWav_DiscardQueuedBlocks();
        if (SendAudioRecord(AUDIO_STREAM_RECORD_ABORT,
                            status.next_sequence,
                            (uint16_t)status.samples_received,
                            NULL, reason) != 0U)
        {
            USART1_Log("Audio stream aborted reason=%u blocks=%u samples=%lu",
                       (unsigned)reason, (unsigned)*sent_sequence,
                       (unsigned long)status.samples_received);
        }
        else
        {
            USART1_Log("Audio stream aborted reason=%u; ABORT transmit failed",
                       (unsigned)reason);
        }
        AudioWav_Release();
        *begin_sent = 0U;
        *sent_sequence = 0U;
        return;
    }

    if (status.state == AUDIO_STREAM_STATE_COMPLETE)
    {
        if ((*sent_sequence != AUDIO_STREAM_BLOCK_COUNT) ||
            (AudioWav_PeekBlock(&block) != AUDIO_STREAM_QUEUE_EMPTY))
        {
            AudioWav_DiscardQueuedBlocks();
            (void)SendAudioRecord(AUDIO_STREAM_RECORD_ABORT,
                                  status.next_sequence,
                                  (uint16_t)status.samples_received,
                                  NULL,
                                  AUDIO_STREAM_ABORT_TRANSMIT_SEQUENCE);
            USART1_Log("Audio stream aborted: transmitted block count mismatch");
            AudioWav_Release();
            *begin_sent = 0U;
            *sent_sequence = 0U;
            return;
        }
        if (SendAudioRecord(AUDIO_STREAM_RECORD_COMPLETE,
                            AUDIO_STREAM_BLOCK_COUNT,
                            AUDIO_STREAM_TOTAL_SAMPLES,
                            NULL, AUDIO_STREAM_ABORT_NONE) != 0U)
        {
            USART1_Log("Audio stream COMPLETE blocks=%u samples=%lu",
                       (unsigned)AUDIO_STREAM_BLOCK_COUNT,
                       (unsigned long)AUDIO_STREAM_TOTAL_SAMPLES);
        }
        else
        {
            USART1_Log("Audio stream failed: COMPLETE transmit error");
        }
        AudioWav_Release();
        *begin_sent = 0U;
        *sent_sequence = 0U;
    }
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
    BaseType_t result = xQueueSend(log_queue, queued_message, 0U);
    if (result != pdPASS && log_messages_dropped != UINT32_MAX)
        ++log_messages_dropped;
    return result;
}

uint32_t App_LogDroppedMessages(void)
{
    return log_messages_dropped;
}

void AppTasks_RecordEvent(uint8_t type, int32_t value)
{
    taskENTER_CRITICAL();
    (void)AppEventBuffer_Push(&app_event_buffer, type,
                              (uint32_t)xTaskGetTickCount(), value);
    taskEXIT_CRITICAL();
}

void AppTasks_GetEventBufferStats(uint8_t *pending, uint32_t *dropped,
                                  uint32_t *max_residence_ticks)
{
    taskENTER_CRITICAL();
    if (pending != NULL)
        *pending = AppEventBuffer_Count(&app_event_buffer);
    if (dropped != NULL)
        *dropped = AppEventBuffer_Dropped(&app_event_buffer);
    if (max_residence_ticks != NULL)
        *max_residence_ticks = max_event_residence_ticks;
    taskEXIT_CRITICAL();
}

uint8_t AppTasks_PeekEvent(AppEvent *event)
{
    uint8_t result;
    taskENTER_CRITICAL();
    result = AppEventBuffer_Peek(&app_event_buffer, event);
    taskEXIT_CRITICAL();
    return result;
}

uint8_t AppTasks_AcknowledgeEvent(uint32_t expected_sequence)
{
    uint8_t result;
    taskENTER_CRITICAL();
    AppEvent event;
    if (AppEventBuffer_Peek(&app_event_buffer, &event) != 0U &&
        event.sequence == expected_sequence)
    {
        const uint32_t latency =
            (uint32_t)xTaskGetTickCount() - event.timestamp_ticks;
        if (latency > max_event_residence_ticks)
            max_event_residence_ticks = latency;
        result = AppEventBuffer_Acknowledge(&app_event_buffer,
                                            expected_sequence);
    }
    else
    {
        result = 0U;
    }
    taskEXIT_CRITICAL();
    return result;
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
#if !AUDIO_WAV_DUMP
    TickType_t last_wake = xTaskGetTickCount();
#else
    TickType_t last_status = xTaskGetTickCount();
#endif
    char queued_message[LOG_MESSAGE_LENGTH];
#if AUDIO_WAV_DUMP
    uint8_t audio_begin_sent = 0U;
    uint16_t audio_sent_sequence = 0U;
#endif

    for (;;)
    {
#if AUDIO_WAV_DUMP
        uint32_t notification_value = 0U;
        (void)xTaskNotifyWait(0U, UINT32_MAX, &notification_value,
                              pdMS_TO_TICKS(1000U));
        if (notification_value != 0U)
        {
            LogAudioStream(&audio_begin_sent, &audio_sent_sequence);
        }
#else
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(1000U));
#endif

#if AUDIO_WAV_DUMP
        if (AudioWav_IsBusy() == 0U)
#endif
        {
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
            while (xQueueReceive(i2c2_sensor_queue, &i2c2_record, 0U) ==
                   pdPASS)
            {
                LogI2C2SensorRecord(&i2c2_record);
            }
            ES8388_VerificationReport verify_report;
            while (xQueueReceive(audio_verify_queue, &verify_report, 0U) ==
                   pdPASS)
            {
                LogES8388Verification(&verify_report);
            }
            AudioStatsRecord audio_record;
            while (xQueueReceive(audio_stats_queue, &audio_record, 0U) ==
                   pdPASS)
            {
                LogAudioStats(&audio_record);
            }
        }

#if !AUDIO_WAV_DUMP
        const TickType_t uptime_ticks = xTaskGetTickCount();
        const UBaseType_t led_stack_watermark =
            uxTaskGetStackHighWaterMark(led_task_handle);
        const UBaseType_t log_stack_watermark =
            uxTaskGetStackHighWaterMark(log_task_handle);
        const UBaseType_t aht_stack_watermark =
            uxTaskGetStackHighWaterMark(aht21_task_handle);
        const UBaseType_t i2c2_stack_watermark =
            uxTaskGetStackHighWaterMark(i2c2_sensor_task_handle);
        const UBaseType_t audio_stack_watermark =
            uxTaskGetStackHighWaterMark(audio_task_handle);
        uint8_t pending_events = 0U;
        uint32_t dropped_events;
        uint32_t event_residence_ticks;
        AppTasks_GetEventBufferStats(&pending_events, &dropped_events,
                                    &event_residence_ticks);

        USART1_Log("uptime=%lu ticks (%lu s) | heap free=%lu B | heap min=%lu B | stack HWM LED=%lu Log=%lu AHT21=%lu I2C2=%lu Audio=%lu words | queue drops log=%lu audio=%lu events=%u/%lu | max latency ms AHT=%lu I2C2=%lu Audio=%lu Event=%lu | reset=%s",
                   (unsigned long)uptime_ticks,
                   (unsigned long)(uptime_ticks / configTICK_RATE_HZ),
                   (unsigned long)xPortGetFreeHeapSize(),
                   (unsigned long)xPortGetMinimumEverFreeHeapSize(),
                   (unsigned long)led_stack_watermark,
                   (unsigned long)log_stack_watermark,
                   (unsigned long)aht_stack_watermark,
                   (unsigned long)i2c2_stack_watermark,
                   (unsigned long)audio_stack_watermark,
                   (unsigned long)App_LogDroppedMessages(),
                   (unsigned long)AudioTask_DroppedStats(),
                   (unsigned)pending_events,
                   (unsigned long)dropped_events,
                   (unsigned long)(((uint64_t)max_aht_queue_latency_ticks *
                                    1000U) / configTICK_RATE_HZ),
                   (unsigned long)(((uint64_t)max_i2c2_queue_latency_ticks *
                                    1000U) / configTICK_RATE_HZ),
                   (unsigned long)(((uint64_t)max_audio_queue_latency_ticks *
                                    1000U) / configTICK_RATE_HZ),
                   (unsigned long)(((uint64_t)event_residence_ticks *
                                    1000U) / configTICK_RATE_HZ),
                   reset_cause);
#else
        const TickType_t uptime_ticks = xTaskGetTickCount();
        if (((uptime_ticks - last_status) >= pdMS_TO_TICKS(1000U)) &&
            (AudioWav_IsBusy() == 0U))
        {
            const UBaseType_t led_stack_watermark =
                uxTaskGetStackHighWaterMark(led_task_handle);
            const UBaseType_t log_stack_watermark =
                uxTaskGetStackHighWaterMark(log_task_handle);
            const UBaseType_t aht_stack_watermark =
                uxTaskGetStackHighWaterMark(aht21_task_handle);
            const UBaseType_t i2c2_stack_watermark =
                uxTaskGetStackHighWaterMark(i2c2_sensor_task_handle);
            const UBaseType_t audio_stack_watermark =
                uxTaskGetStackHighWaterMark(audio_task_handle);
            uint8_t pending_events = 0U;
            uint32_t dropped_events;
            uint32_t event_residence_ticks;
            AppTasks_GetEventBufferStats(&pending_events, &dropped_events,
                                        &event_residence_ticks);
            USART1_Log("uptime=%lu ticks (%lu s) | heap free=%lu B | heap min=%lu B | stack HWM LED=%lu Log=%lu AHT21=%lu I2C2=%lu Audio=%lu words | queue drops log=%lu audio=%lu events=%u/%lu | max latency ms AHT=%lu I2C2=%lu Audio=%lu Event=%lu | reset=%s",
                       (unsigned long)uptime_ticks,
                       (unsigned long)(uptime_ticks / configTICK_RATE_HZ),
                       (unsigned long)xPortGetFreeHeapSize(),
                       (unsigned long)xPortGetMinimumEverFreeHeapSize(),
                       (unsigned long)led_stack_watermark,
                       (unsigned long)log_stack_watermark,
                       (unsigned long)aht_stack_watermark,
                       (unsigned long)i2c2_stack_watermark,
                       (unsigned long)audio_stack_watermark,
                       (unsigned long)App_LogDroppedMessages(),
                       (unsigned long)AudioTask_DroppedStats(),
                       (unsigned)pending_events,
                       (unsigned long)dropped_events,
                       (unsigned long)(((uint64_t)max_aht_queue_latency_ticks *
                                        1000U) / configTICK_RATE_HZ),
                       (unsigned long)(((uint64_t)max_i2c2_queue_latency_ticks *
                                        1000U) / configTICK_RATE_HZ),
                       (unsigned long)(((uint64_t)max_audio_queue_latency_ticks *
                                        1000U) / configTICK_RATE_HZ),
                       (unsigned long)(((uint64_t)event_residence_ticks *
                                        1000U) / configTICK_RATE_HZ),
                       reset_cause);
            last_status = uptime_ticks;
        }
#endif
    }
}

void AppTasks_Create(void)
{
    Swi2c_Init();
    I2C2_BusInit();
    AppEventBuffer_Init(&app_event_buffer);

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
#if AUDIO_WAV_DUMP
    audio_task_context.wav_consumer_task = log_task_handle;
#endif
    /* AHT21 retries 3 total attempts per cycle, about 50 ms apart. */
    if (xTaskCreate(AHT21_SensorTask, "AHT21", 256U, sensor_queue, 1U,
                    &aht21_task_handle) != pdPASS)
    {
        Error_Handler();
    }
    if (xTaskCreate(I2C2SensorTask, "I2C2Sensor", 384U,
                    i2c2_sensor_queue, 1U, &i2c2_sensor_task_handle) != pdPASS)
    {
        Error_Handler();
    }
    if (xTaskCreate(AudioTask, "Audio", 512U, &audio_task_context, 3U,
                    &audio_task_handle) != pdPASS)
    {
        Error_Handler();
    }
}

void AppTasks_Start(void)
{
    AppTasks_Create();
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
