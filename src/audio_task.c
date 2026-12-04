#include "audio_task.h"

#include "audio_capture.h"
#include "es8388.h"
#include "FreeRTOS.h"
#include "task.h"

#include <limits.h>
#include <stddef.h>

#define AUDIO_TASK_STACK_WORDS 512U
#define AUDIO_WINDOW_TICKS     pdMS_TO_TICKS(1000U)
#define AUDIO_SETTLE_TICKS     pdMS_TO_TICKS(500U)

#ifndef AUDIO_DEBUG_CONTINUE_ON_VERIFY_MISMATCH
#define AUDIO_DEBUG_CONTINUE_ON_VERIFY_MISMATCH 0
#endif

static void ResetExtrema(int16_t *left_min, int16_t *left_max,
                         int16_t *right_min, int16_t *right_max)
{
    *left_min = INT16_MAX;
    *left_max = INT16_MIN;
    *right_min = INT16_MAX;
    *right_max = INT16_MIN;
}

static void AccumulateHalf(const int16_t *samples, int16_t *left_min,
                           int16_t *left_max, int16_t *right_min,
                           int16_t *right_max)
{
    for (uint32_t frame = 0U; frame < AUDIO_DMA_FRAMES_PER_HALF; ++frame)
    {
        const int16_t left = samples[2U * frame];
        const int16_t right = samples[(2U * frame) + 1U];
        if (left < *left_min) *left_min = left;
        if (left > *left_max) *left_max = left;
        if (right < *right_min) *right_min = right;
        if (right > *right_max) *right_max = right;
    }
}

static BaseType_t QueueStats(QueueHandle_t queue, AudioState state,
                             const ES8388_Failure *failure,
                             uint8_t verify_mismatches,
                             uint32_t half_count, uint32_t full_count,
                             uint32_t overruns, int16_t left_min,
                             int16_t left_max, int16_t right_min,
                             int16_t right_max)
{
    AudioStatsRecord record = {0};
    record.state = state;
    if (failure != NULL)
    {
        record.fault_reg = failure->reg;
        record.fault_expected = failure->expected;
        record.fault_actual = failure->actual;
    }
    record.verify_mismatches = verify_mismatches;
    record.half_callbacks = half_count;
    record.full_callbacks = full_count;
    record.overruns = overruns;
    record.sample_rate_millihz = AudioCapture_GetSampleRateMilliHz();
    record.left_min = (left_min == INT16_MAX) ? 0 : left_min;
    record.left_max = (left_max == INT16_MIN) ? 0 : left_max;
    record.right_min = (right_min == INT16_MAX) ? 0 : right_min;
    record.right_max = (right_max == INT16_MIN) ? 0 : right_max;
    record.heap_free = (uint32_t)xPortGetFreeHeapSize();
    record.heap_min = (uint32_t)xPortGetMinimumEverFreeHeapSize();
    record.stack_high_water = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
    return xQueueSend(queue, &record, 0U);
}

void AudioTask(void *argument)
{
    AudioTaskContext *context = (AudioTaskContext *)argument;
    AudioState state = AUDIO_STATE_STARTING;
    ES8388_Failure failure = {0};
    ES8388_VerificationReport verify_report = {0};
    int16_t left_min;
    int16_t left_max;
    int16_t right_min;
    int16_t right_max;
    ResetExtrema(&left_min, &left_max, &right_min, &right_max);

    if (AudioCapture_Start(xTaskGetCurrentTaskHandle()) != HAL_OK)
    {
        state = AUDIO_STATE_FAULT;
        failure.reg = 0xFFU; /* I2S clock/DMA startup fault marker. */
        failure.expected = 0U;
        failure.actual = 0U;
        failure.bus_status = I2C2_BUS_OK;
        AudioCapture_Stop();
    }
    else
    {
        const ES8388_Status codec_status = ES8388_Initialize(
            &verify_report, &failure);
        if (context->verify_queue != NULL)
        {
            (void)xQueueSend(context->verify_queue, &verify_report, 0U);
        }

        if (codec_status == ES8388_STATUS_OK)
        {
            state = AUDIO_STATE_READY;
        }
        else if ((codec_status == ES8388_STATUS_READBACK) &&
                 (verify_report.io_error_count == 0U))
        {
#if AUDIO_DEBUG_CONTINUE_ON_VERIFY_MISMATCH
            state = AUDIO_STATE_WARNING;
#else
            state = AUDIO_STATE_FAULT;
            AudioCapture_Stop();
#endif
        }
        else
        {
            state = AUDIO_STATE_FAULT;
            AudioCapture_Stop();
        }
    }

    const TickType_t adc_ready_tick = xTaskGetTickCount();
    TickType_t last_report = adc_ready_tick;
    uint32_t half_base = AudioCapture_GetHalfCount();
    uint32_t full_base = AudioCapture_GetFullCount();
    uint32_t overrun_total = 0U;

    for (;;)
    {
        uint32_t notifications = 0U;
        (void)xTaskNotifyWait(0U, UINT32_MAX, &notifications,
                              pdMS_TO_TICKS(20U));

        if ((state == AUDIO_STATE_READY) || (state == AUDIO_STATE_WARNING))
        {
            if (AudioCapture_HasError() != 0U)
            {
                state = AUDIO_STATE_FAULT;
            }
            else if ((xTaskGetTickCount() - adc_ready_tick) >= AUDIO_SETTLE_TICKS)
            {
                if ((notifications & (AUDIO_NOTIFY_HALF | AUDIO_NOTIFY_FULL)) ==
                    (AUDIO_NOTIFY_HALF | AUDIO_NOTIFY_FULL))
                {
                    ++overrun_total;
                }
                else if ((notifications & AUDIO_NOTIFY_HALF) != 0U)
                {
                    AccumulateHalf(AudioCapture_GetHalf(0U), &left_min,
                                   &left_max, &right_min, &right_max);
                }
                else if ((notifications & AUDIO_NOTIFY_FULL) != 0U)
                {
                    AccumulateHalf(AudioCapture_GetHalf(1U), &left_min,
                                   &left_max, &right_min, &right_max);
                }
            }
        }

        const TickType_t now = xTaskGetTickCount();
        if ((now - last_report) >= AUDIO_WINDOW_TICKS)
        {
            const uint32_t half_now = AudioCapture_GetHalfCount();
            const uint32_t full_now = AudioCapture_GetFullCount();
            const uint32_t half_rate = half_now - half_base;
            const uint32_t full_rate = full_now - full_base;
            (void)QueueStats(context->stats_queue, state, &failure,
                             verify_report.mismatch_count, half_rate, full_rate,
                             overrun_total, left_min, left_max,
                             right_min, right_max);
            half_base = half_now;
            full_base = full_now;
            last_report = now;
            ResetExtrema(&left_min, &left_max, &right_min, &right_max);
        }
    }
}

const char *AudioStateName(AudioState state)
{
    switch (state)
    {
    case AUDIO_STATE_STARTING: return "STARTING";
    case AUDIO_STATE_READY: return "READY";
    case AUDIO_STATE_WARNING: return "WARNING";
    case AUDIO_STATE_FAULT: return "AUDIO_FAULT";
    default: return "FAULT";
    }
}
