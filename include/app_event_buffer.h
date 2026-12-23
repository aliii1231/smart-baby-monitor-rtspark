#ifndef APP_EVENT_BUFFER_H
#define APP_EVENT_BUFFER_H

#include <stdint.h>

#define APP_EVENT_BUFFER_CAPACITY 16U

typedef enum
{
    APP_EVENT_AHT21_STATUS = 1U,
    APP_EVENT_ICM20608_STATUS,
    APP_EVENT_AP3216C_STATUS,
    APP_EVENT_AUDIO_STATE,
    APP_EVENT_AUDIO_OVERRUN,
    APP_EVENT_WIFI_STATE
} AppEventType;

typedef struct
{
    uint32_t sequence;
    uint32_t timestamp_ticks;
    uint8_t type;
    int32_t value;
} AppEvent;

typedef struct
{
    AppEvent entries[APP_EVENT_BUFFER_CAPACITY];
    uint32_t next_sequence;
    uint32_t dropped;
    uint8_t head;
    uint8_t count;
} AppEventBuffer;

void AppEventBuffer_Init(AppEventBuffer *buffer);
uint8_t AppEventBuffer_Push(AppEventBuffer *buffer, uint8_t type,
                            uint32_t timestamp_ticks, int32_t value);
uint8_t AppEventBuffer_Peek(const AppEventBuffer *buffer, AppEvent *event);
uint8_t AppEventBuffer_Acknowledge(AppEventBuffer *buffer,
                                   uint32_t expected_sequence);
uint8_t AppEventBuffer_Count(const AppEventBuffer *buffer);
uint32_t AppEventBuffer_Dropped(const AppEventBuffer *buffer);

#endif
