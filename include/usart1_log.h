#ifndef USART1_LOG_H
#define USART1_LOG_H

#include "FreeRTOS.h"
#include "semphr.h"

void USART1_Log_Init(void);
void USART1_Log_SetMutex(SemaphoreHandle_t mutex);
void USART1_Log(const char *format, ...);

#endif
