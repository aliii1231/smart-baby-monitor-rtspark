#include "audio_stream_queue.h"

#include <stddef.h>

void AudioStreamBlockQueue_Init(AudioStreamBlockQueue *queue)
{
    if (queue == NULL)
    {
        return;
    }

    queue->head = 0U;
    queue->tail = 0U;
    queue->count = 0U;
    queue->reservation_active = 0U;
}

AudioStreamQueueResult AudioStreamBlockQueue_Reserve(
    AudioStreamBlockQueue *queue,
    AudioStreamBlock **block)
{
    if ((queue == NULL) || (block == NULL))
    {
        return AUDIO_STREAM_QUEUE_INVALID_ARGUMENT;
    }
    if (queue->reservation_active != 0U)
    {
        return AUDIO_STREAM_QUEUE_INVALID_STATE;
    }
    if (queue->count >= AUDIO_STREAM_QUEUE_CAPACITY)
    {
        return AUDIO_STREAM_QUEUE_FULL;
    }

    queue->reservation_active = 1U;
    *block = &queue->blocks[queue->head];
    return AUDIO_STREAM_QUEUE_OK;
}

AudioStreamQueueResult AudioStreamBlockQueue_Commit(
    AudioStreamBlockQueue *queue,
    AudioStreamBlock *block)
{
    if ((queue == NULL) || (block == NULL))
    {
        return AUDIO_STREAM_QUEUE_INVALID_ARGUMENT;
    }
    if ((queue->reservation_active == 0U) ||
        (block != &queue->blocks[queue->head]) ||
        (queue->count >= AUDIO_STREAM_QUEUE_CAPACITY))
    {
        return AUDIO_STREAM_QUEUE_INVALID_STATE;
    }

    queue->head = (uint8_t)((queue->head + 1U) %
                            AUDIO_STREAM_QUEUE_CAPACITY);
    ++queue->count;
    queue->reservation_active = 0U;
    return AUDIO_STREAM_QUEUE_OK;
}

AudioStreamQueueResult AudioStreamBlockQueue_Cancel(
    AudioStreamBlockQueue *queue,
    AudioStreamBlock *block)
{
    if ((queue == NULL) || (block == NULL))
    {
        return AUDIO_STREAM_QUEUE_INVALID_ARGUMENT;
    }
    if ((queue->reservation_active == 0U) ||
        (block != &queue->blocks[queue->head]))
    {
        return AUDIO_STREAM_QUEUE_INVALID_STATE;
    }

    queue->reservation_active = 0U;
    return AUDIO_STREAM_QUEUE_OK;
}

AudioStreamQueueResult AudioStreamBlockQueue_Peek(
    AudioStreamBlockQueue *queue,
    const AudioStreamBlock **block)
{
    if ((queue == NULL) || (block == NULL))
    {
        return AUDIO_STREAM_QUEUE_INVALID_ARGUMENT;
    }
    if (queue->count == 0U)
    {
        return AUDIO_STREAM_QUEUE_EMPTY;
    }

    *block = &queue->blocks[queue->tail];
    return AUDIO_STREAM_QUEUE_OK;
}

AudioStreamQueueResult AudioStreamBlockQueue_Release(
    AudioStreamBlockQueue *queue)
{
    if (queue == NULL)
    {
        return AUDIO_STREAM_QUEUE_INVALID_ARGUMENT;
    }
    if (queue->count == 0U)
    {
        return AUDIO_STREAM_QUEUE_EMPTY;
    }

    queue->tail = (uint8_t)((queue->tail + 1U) %
                            AUDIO_STREAM_QUEUE_CAPACITY);
    --queue->count;
    return AUDIO_STREAM_QUEUE_OK;
}

AudioStreamQueueResult AudioStreamBlockQueue_Clear(
    AudioStreamBlockQueue *queue)
{
    if (queue == NULL)
    {
        return AUDIO_STREAM_QUEUE_INVALID_ARGUMENT;
    }
    if (queue->reservation_active != 0U)
    {
        return AUDIO_STREAM_QUEUE_INVALID_STATE;
    }

    queue->head = 0U;
    queue->tail = 0U;
    queue->count = 0U;
    return AUDIO_STREAM_QUEUE_OK;
}
