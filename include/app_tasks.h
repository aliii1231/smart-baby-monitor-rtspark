#ifndef APP_TASKS_H
#define APP_TASKS_H

#include "FreeRTOS.h"
#include "semphr.h"
#include "app_event_buffer.h"

#include <stdint.h>

void AppTasks_Start(void);
void AppTasks_Create(void);
void AppTasks_SetResetCause(const char *cause);
void App_LogSetMutex(SemaphoreHandle_t mutex);
BaseType_t App_LogMessage(const char *message);
uint32_t App_LogDroppedMessages(void);
void AppTasks_RecordEvent(uint8_t type, int32_t value);
void AppTasks_GetEventBufferStats(uint8_t *pending, uint32_t *dropped,
                                 uint32_t *max_residence_ticks);
uint8_t AppTasks_PeekEvent(AppEvent *event);
uint8_t AppTasks_AcknowledgeEvent(uint32_t expected_sequence);

#endif /* APP_TASKS_H */
