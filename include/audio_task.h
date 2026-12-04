#ifndef AUDIO_TASK_H
#define AUDIO_TASK_H

#include "FreeRTOS.h"
#include "queue.h"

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
} AudioTaskContext;

typedef struct
{
    AudioState state;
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
    uint32_t heap_free;
    uint32_t heap_min;
    uint32_t stack_high_water;
} AudioStatsRecord;

void AudioTask(void *argument);
const char *AudioStateName(AudioState state);

#endif
