#include "audio_task.h"

#include "audio_capture.h"
#include "audio_features.h"
#include "es8388.h"
#include "FreeRTOS.h"
#include "task.h"

#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
#include "app_tasks.h"
#include "audio_wav.h"
#endif

#include <limits.h>
#include <stddef.h>

#define AUDIO_TASK_STACK_WORDS 512U
#define AUDIO_WINDOW_TICKS     pdMS_TO_TICKS(1000U)
#define AUDIO_SETTLE_TICKS     pdMS_TO_TICKS(500U)

static volatile uint32_t dropped_stats_records;

uint32_t AudioTask_DroppedStats(void)
{
    return dropped_stats_records;
}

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

static void AccumulateHalf(const int16_t *samples,
                           AudioFeatureAccumulator *feature_accumulator,
                           int16_t *left_min,
                           int16_t *left_max, int16_t *right_min,
                           int16_t *right_max)
{
    int16_t left_block[AUDIO_DMA_FRAMES_PER_HALF];
    for (uint32_t frame = 0U; frame < AUDIO_DMA_FRAMES_PER_HALF; ++frame)
    {
        const int16_t left = samples[2U * frame];
        const int16_t right = samples[(2U * frame) + 1U];
        left_block[frame] = left;
        if (left < *left_min) *left_min = left;
        if (left > *left_max) *left_max = left;
        if (right < *right_min) *right_min = right;
        if (right > *right_max) *right_max = right;
    }
    AudioFeatureAccumulator_Add(feature_accumulator, left_block,
                                AUDIO_DMA_FRAMES_PER_HALF);
}

static BaseType_t QueueStats(QueueHandle_t queue, AudioState state,
                             const ES8388_Failure *failure,
                             uint8_t verify_mismatches,
                             const AudioFeatures *features,
                             uint32_t half_count, uint32_t full_count,
                             uint32_t overruns, int16_t left_min,
                             int16_t left_max, int16_t right_min,
                             int16_t right_max)
{
    AudioStatsRecord record = {0};
    record.state = state;
    record.timestamp_ticks = xTaskGetTickCount();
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
    if (features != NULL)
    {
        record.left_dc_mean = features->dc_mean;
        record.left_peak = features->peak;
        record.left_rms = features->rms;
        record.left_clip_count = features->clip_count;
    }
    record.heap_free = (uint32_t)xPortGetFreeHeapSize();
    record.heap_min = (uint32_t)xPortGetMinimumEverFreeHeapSize();
    record.stack_high_water = (uint32_t)uxTaskGetStackHighWaterMark(NULL);
    BaseType_t result = xQueueSend(queue, &record, 0U);
    if (result != pdPASS && dropped_stats_records != UINT32_MAX)
        ++dropped_stats_records;
    return result;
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
    AudioFeatureAccumulator feature_accumulator;
    AudioFeatures features = {0};
    uint8_t feature_window_started = 0U;
    ResetExtrema(&left_min, &left_max, &right_min, &right_max);
    AudioFeatureAccumulator_Reset(&feature_accumulator);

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
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
    uint32_t wav_last_half_callbacks = 0U;
    uint32_t wav_last_full_callbacks = 0U;
#endif

#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
    if ((state == AUDIO_STATE_READY) || (state == AUDIO_STATE_WARNING))
    {
        AudioWav_Init(context->wav_consumer_task);
    }
#endif

    for (;;)
    {
        uint32_t notifications = 0U;
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
        const TickType_t wait_ticks = pdMS_TO_TICKS(5U);
#else
        const TickType_t wait_ticks = pdMS_TO_TICKS(20U);
#endif
        (void)xTaskNotifyWait(0U, UINT32_MAX, &notifications,
                              wait_ticks);

        if ((state == AUDIO_STATE_READY) || (state == AUDIO_STATE_WARNING))
        {
            if (AudioCapture_HasError() != 0U)
            {
                state = AUDIO_STATE_FAULT;
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
                if (AudioWav_IsRecording() != 0U)
                {
                    AudioWav_Abort(AUDIO_STREAM_ABORT_DMA_OVERRUN);
                }
#endif
            }
            else
            {
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
                if (AudioWav_IsRecording() != 0U)
                {
                    const uint32_t half_now = AudioCapture_GetHalfCount();
                    const uint32_t full_now = AudioCapture_GetFullCount();
                    const uint32_t half_delta =
                        half_now - wav_last_half_callbacks;
                    const uint32_t full_delta =
                        full_now - wav_last_full_callbacks;
                    const uint32_t callback_delta = half_delta + full_delta;
                    if (callback_delta > 1U)
                    {
                        AudioWav_Abort(AUDIO_STREAM_ABORT_MISSING_BLOCK);
                    }
                    else if (callback_delta == 1U)
                    {
                        const uint8_t half_index =
                            (half_delta == 1U) ? 0U : 1U;
                        if (AudioWav_AppendHalf(
                                AudioCapture_GetHalf(half_index)) == 0U)
                        {
                            (void)App_LogMessage(
                                "WAV capture aborted: block enqueue/validation failure");
                        }
                    }
                    wav_last_half_callbacks = half_now;
                    wav_last_full_callbacks = full_now;
                }
#endif
                if ((notifications & (AUDIO_NOTIFY_HALF | AUDIO_NOTIFY_FULL)) ==
                    (AUDIO_NOTIFY_HALF | AUDIO_NOTIFY_FULL))
                {
                    ++overrun_total;
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
                    if (AudioWav_IsRecording() != 0U)
                    {
                        AudioWav_Abort(AUDIO_STREAM_ABORT_DMA_OVERRUN);
                        (void)App_LogMessage("WAV capture aborted: DMA overrun");
                    }
#endif
                }
                else if (((notifications & AUDIO_NOTIFY_HALF) != 0U) ||
                         ((notifications & AUDIO_NOTIFY_FULL) != 0U))
                {
                    const uint8_t half_index =
                        ((notifications & AUDIO_NOTIFY_HALF) != 0U) ? 0U : 1U;
                    const TickType_t now = xTaskGetTickCount();
                    uint8_t started_window_now = 0U;
                    if ((feature_window_started == 0U) &&
                        ((now - adc_ready_tick) >= AUDIO_SETTLE_TICKS))
                    {
                        feature_window_started = 1U;
                        started_window_now = 1U;
                        last_report = now;
                        half_base = AudioCapture_GetHalfCount();
                        full_base = AudioCapture_GetFullCount();
                        AudioFeatureAccumulator_Reset(&feature_accumulator);
                        ResetExtrema(&left_min, &left_max,
                                     &right_min, &right_max);
                    }
                    if ((feature_window_started != 0U) &&
                        (started_window_now == 0U))
                    {
                        if (half_index == 0U)
                        {
                            AccumulateHalf(AudioCapture_GetHalf(0U),
                                           &feature_accumulator, &left_min,
                                           &left_max, &right_min, &right_max);
                        }
                        else
                        {
                            AccumulateHalf(AudioCapture_GetHalf(1U),
                                           &feature_accumulator, &left_min,
                                           &left_max, &right_min, &right_max);
                        }
                    }
                }
            }
        }

#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
        uint8_t wav_start_requested = 0U;
#if defined(PHASE6_APP_INTEGRATION) && PHASE6_APP_INTEGRATION
        wav_start_requested = AudioWav_TakeStartRequest();
#else
        wav_start_requested = AudioWav_PollButtonPress();
#endif
        if (((state == AUDIO_STATE_READY) ||
             (state == AUDIO_STATE_WARNING)) &&
            wav_start_requested != 0U &&
            (AudioWav_IsBusy() == 0U))
        {
            if (AudioWav_Start() == 0U)
            {
                (void)App_LogMessage("WAV capture start failed");
            }
            else
            {
                wav_last_half_callbacks = AudioCapture_GetHalfCount();
                wav_last_full_callbacks = AudioCapture_GetFullCount();
            }
        }
        AudioWav_CheckTimeout(xTaskGetTickCount());
#endif

        const TickType_t now = xTaskGetTickCount();
        if (((feature_window_started != 0U) &&
             ((now - last_report) >= AUDIO_WINDOW_TICKS)) ||
            ((state == AUDIO_STATE_FAULT) &&
             ((now - last_report) >= AUDIO_WINDOW_TICKS)))
        {
            const uint32_t half_now = AudioCapture_GetHalfCount();
            const uint32_t full_now = AudioCapture_GetFullCount();
            const uint32_t half_rate = half_now - half_base;
            const uint32_t full_rate = full_now - full_base;
            const AudioFeatures *feature_ptr = NULL;
            if (feature_window_started != 0U)
            {
                if (AudioFeatureAccumulator_Finish(&feature_accumulator,
                                                   &features) != 0U)
                {
                    feature_ptr = &features;
                }
            }
            (void)QueueStats(context->stats_queue, state, &failure,
                             verify_report.mismatch_count, feature_ptr,
                             half_rate, full_rate,
                             overrun_total, left_min, left_max,
                             right_min, right_max);
            half_base = half_now;
            full_base = full_now;
            last_report = now;
            if (feature_window_started != 0U)
            {
                AudioFeatureAccumulator_Reset(&feature_accumulator);
                ResetExtrema(&left_min, &left_max, &right_min, &right_max);
            }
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
