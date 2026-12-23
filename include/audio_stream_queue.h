#ifndef AUDIO_STREAM_QUEUE_H
#define AUDIO_STREAM_QUEUE_H

#include "audio_stream.h"

#include <stdint.h>

#define AUDIO_STREAM_QUEUE_CAPACITY 4U

typedef struct
{
    uint16_t sequence;
    uint16_t sample_count;
    int16_t samples[AUDIO_STREAM_BLOCK_SAMPLES];
} AudioStreamBlock;

typedef struct
{
    AudioStreamBlock blocks[AUDIO_STREAM_QUEUE_CAPACITY];
    uint8_t head;
    uint8_t tail;
    uint8_t count;
    uint8_t reservation_active;
} AudioStreamBlockQueue;

typedef enum
{
    AUDIO_STREAM_QUEUE_OK = 0,
    AUDIO_STREAM_QUEUE_FULL,
    AUDIO_STREAM_QUEUE_EMPTY,
    AUDIO_STREAM_QUEUE_INVALID_ARGUMENT,
    AUDIO_STREAM_QUEUE_INVALID_STATE
} AudioStreamQueueResult;

void AudioStreamBlockQueue_Init(AudioStreamBlockQueue *queue);
AudioStreamQueueResult AudioStreamBlockQueue_Reserve(
    AudioStreamBlockQueue *queue,
    AudioStreamBlock **block);
AudioStreamQueueResult AudioStreamBlockQueue_Commit(
    AudioStreamBlockQueue *queue,
    AudioStreamBlock *block);
AudioStreamQueueResult AudioStreamBlockQueue_Cancel(
    AudioStreamBlockQueue *queue,
    AudioStreamBlock *block);
AudioStreamQueueResult AudioStreamBlockQueue_Peek(
    AudioStreamBlockQueue *queue,
    const AudioStreamBlock **block);
AudioStreamQueueResult AudioStreamBlockQueue_Release(
    AudioStreamBlockQueue *queue);
AudioStreamQueueResult AudioStreamBlockQueue_Clear(
    AudioStreamBlockQueue *queue);

#endif
