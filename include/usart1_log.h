#ifndef USART1_LOG_H
#define USART1_LOG_H

#include "FreeRTOS.h"
#include "semphr.h"
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
#include "audio_stream_frame.h"
#endif

#include <stdint.h>

void USART1_Log_Init(void);
void USART1_Log_SetMutex(SemaphoreHandle_t mutex);
void USART1_Log(const char *format, ...);
#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
uint8_t USART1_SendAudioStreamFrame(const AudioStreamFrame *frame);
#endif

#endif
