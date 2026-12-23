#ifndef AUDIO_CAPTURE_H
#define AUDIO_CAPTURE_H

#include "FreeRTOS.h"
#include "task.h"
#include "stm32f4xx_hal.h"

#include <stdint.h>

#define AUDIO_DMA_FRAMES_PER_HALF 160U
#define AUDIO_DMA_WORDS_PER_HALF  (AUDIO_DMA_FRAMES_PER_HALF * 2U)
#define AUDIO_DMA_WORDS_TOTAL     (AUDIO_DMA_WORDS_PER_HALF * 2U)
#define AUDIO_NOTIFY_HALF         (1UL << 0)
#define AUDIO_NOTIFY_FULL         (1UL << 1)

HAL_StatusTypeDef AudioCapture_Start(TaskHandle_t task_handle);
void AudioCapture_Stop(void);
const int16_t *AudioCapture_GetHalf(uint8_t half_index);
uint32_t AudioCapture_GetHalfCount(void);
uint32_t AudioCapture_GetFullCount(void);
uint32_t AudioCapture_GetSampleRateMilliHz(void);
uint8_t AudioCapture_HasError(void);

#endif
