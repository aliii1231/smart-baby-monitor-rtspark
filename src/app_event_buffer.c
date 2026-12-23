#include "app_event_buffer.h"

#include <stddef.h>
#include <string.h>

void AppEventBuffer_Init(AppEventBuffer *buffer)
{
    if (buffer != NULL)
        memset(buffer, 0, sizeof(*buffer));
}

uint8_t AppEventBuffer_Push(AppEventBuffer *buffer, uint8_t type,
                            uint32_t timestamp_ticks, int32_t value)
{
    uint8_t index;
    if (buffer == NULL || type == 0U)
        return 0U;

    if (buffer->count == APP_EVENT_BUFFER_CAPACITY)
    {
        buffer->head = (uint8_t)((buffer->head + 1U) %
                                 APP_EVENT_BUFFER_CAPACITY);
        --buffer->count;
        if (buffer->dropped != UINT32_MAX)
            ++buffer->dropped;
    }
    index = (uint8_t)((buffer->head + buffer->count) %
                      APP_EVENT_BUFFER_CAPACITY);
    buffer->entries[index].sequence = buffer->next_sequence++;
    buffer->entries[index].timestamp_ticks = timestamp_ticks;
    buffer->entries[index].type = type;
    buffer->entries[index].value = value;
    ++buffer->count;
    return 1U;
}

uint8_t AppEventBuffer_Peek(const AppEventBuffer *buffer, AppEvent *event)
{
    if (buffer == NULL || event == NULL || buffer->count == 0U)
        return 0U;
    *event = buffer->entries[buffer->head];
    return 1U;
}

uint8_t AppEventBuffer_Acknowledge(AppEventBuffer *buffer,
                                   uint32_t expected_sequence)
{
    if (buffer == NULL || buffer->count == 0U)
        return 0U;
    if (buffer->entries[buffer->head].sequence != expected_sequence)
        return 0U;
    buffer->head = (uint8_t)((buffer->head + 1U) %
                             APP_EVENT_BUFFER_CAPACITY);
    --buffer->count;
    return 1U;
}

uint8_t AppEventBuffer_Count(const AppEventBuffer *buffer)
{
    return buffer == NULL ? 0U : buffer->count;
}

uint32_t AppEventBuffer_Dropped(const AppEventBuffer *buffer)
{
    return buffer == NULL ? 0U : buffer->dropped;
}
