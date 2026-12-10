#ifndef AUDIO_TASK_H
#define AUDIO_TASK_H

#include "FreeRTOS.h"
#include "queue.h"
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
#include "task.h"
#endif

#include <stdint.h>

typedef enum
{
    AUDIO_STATE_STARTING = 0,
    AUDIO_STATE_READY,
    AUDIO_STATE_WARNING,
    AUDIO_STATE_FAULT
} AudioState;

typedef struct
{
    QueueHandle_t stats_queue;
    QueueHandle_t verify_queue;
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
    TaskHandle_t wav_consumer_task;
#endif
} AudioTaskContext;

typedef struct
{
    AudioState state;
    TickType_t timestamp_ticks;
    uint8_t fault_reg;
    uint8_t fault_expected;
    uint8_t fault_actual;
    uint8_t verify_mismatches;
    uint32_t half_callbacks;
    uint32_t full_callbacks;
    uint32_t overruns;
    uint32_t sample_rate_millihz;
    int16_t left_min;
    int16_t left_max;
    int16_t right_min;
    int16_t right_max;
    int32_t left_dc_mean;
    uint32_t left_peak;
    uint32_t left_rms;
    uint32_t left_clip_count;
    uint32_t heap_free;
    uint32_t heap_min;
    uint32_t stack_high_water;
} AudioStatsRecord;

void AudioTask(void *argument);
const char *AudioStateName(AudioState state);
uint32_t AudioTask_DroppedStats(void);

#endif
