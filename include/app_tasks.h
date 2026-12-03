#ifndef APP_TASKS_H
#define APP_TASKS_H

#include "FreeRTOS.h"
#include "semphr.h"

void AppTasks_Start(void);
void AppTasks_SetResetCause(const char *cause);
void App_LogSetMutex(SemaphoreHandle_t mutex);
BaseType_t App_LogMessage(const char *message);

#endif /* APP_TASKS_H */
