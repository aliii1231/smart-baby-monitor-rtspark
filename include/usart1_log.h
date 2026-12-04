#ifndef USART1_LOG_H
#define USART1_LOG_H

#include "FreeRTOS.h"
#include "semphr.h"

#include <stdint.h>

void USART1_Log_Init(void);
void USART1_Log_SetMutex(SemaphoreHandle_t mutex);
void USART1_Log(const char *format, ...);
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
uint8_t USART1_SendWavPcm16Mono(const int16_t *samples,
                               uint32_t sample_count);
#endif

#endif
