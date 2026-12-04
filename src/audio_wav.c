#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP

#include "audio_wav.h"

#include "audio_capture.h"
#include "FreeRTOS.h"
#include "stm32f4xx_hal.h"
#include "task.h"

#include <stddef.h>
#include <string.h>

#define AUDIO_WAV_SAMPLE_RATE       16000U
#define AUDIO_WAV_CLIP_SAMPLES      AUDIO_WAV_SAMPLE_RATE
#define AUDIO_WAV_BUTTON_DEBOUNCE   pdMS_TO_TICKS(30U)

/* One second of mono PCM16, placed in normal SRAM and never heap-allocated. */
static int16_t wav_samples[AUDIO_WAV_CLIP_SAMPLES];
static uint32_t wav_sample_count;
static TickType_t button_candidate_since;
static uint8_t button_initialized;
static uint8_t button_candidate_pressed;
static uint8_t button_stable_pressed;
static uint8_t button_armed;
static uint8_t capture_active;
static uint8_t clip_ready;
static uint8_t clip_queued;

static uint8_t ReadButtonPressed(void)
{
    return (uint8_t)(HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_4) == GPIO_PIN_RESET);
}

void AudioWav_Init(void)
{
    __HAL_RCC_GPIOC_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_4;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &gpio);

    button_candidate_pressed = ReadButtonPressed();
    button_stable_pressed = button_candidate_pressed;
    button_candidate_since = xTaskGetTickCount();
    button_armed = (uint8_t)(button_stable_pressed == 0U);
    button_initialized = 1U;
    capture_active = 0U;
    clip_ready = 0U;
    clip_queued = 0U;
    wav_sample_count = 0U;
}

uint8_t AudioWav_PollButtonPress(void)
{
    if (button_initialized == 0U)
    {
        return 0U;
    }
    const TickType_t now = xTaskGetTickCount();
    const uint8_t raw_pressed = ReadButtonPressed();
    if (raw_pressed != button_candidate_pressed)
    {
        button_candidate_pressed = raw_pressed;
        button_candidate_since = now;
    }
    if ((button_candidate_pressed != button_stable_pressed) &&
        ((now - button_candidate_since) >= AUDIO_WAV_BUTTON_DEBOUNCE))
    {
        button_stable_pressed = button_candidate_pressed;
        if (button_stable_pressed == 0U)
        {
            if (button_armed != 0U)
            {
                button_armed = 0U;
                return 1U;
            }
        }
        else
        {
            button_armed = 1U;
        }
    }
    return 0U;
}

uint8_t AudioWav_IsBusy(void)
{
    return (uint8_t)((capture_active != 0U) || (clip_ready != 0U));
}

uint8_t AudioWav_IsRecording(void)
{
    return capture_active;
}

void AudioWav_Start(void)
{
    if (AudioWav_IsBusy() == 0U)
    {
        wav_sample_count = 0U;
        capture_active = 1U;
        clip_ready = 0U;
        clip_queued = 0U;
    }
}

uint8_t AudioWav_AppendHalf(const int16_t *interleaved_stereo)
{
    if ((capture_active == 0U) || (interleaved_stereo == NULL))
    {
        return 0U;
    }

    for (uint32_t frame = 0U; frame < AUDIO_DMA_FRAMES_PER_HALF; ++frame)
    {
        wav_samples[wav_sample_count++] = interleaved_stereo[2U * frame];
        if (wav_sample_count == AUDIO_WAV_CLIP_SAMPLES)
        {
            capture_active = 0U;
            clip_ready = 1U;
            return 1U;
        }
    }
    return 0U;
}

uint8_t AudioWav_QueuePending(void)
{
    return (uint8_t)((clip_ready != 0U) && (clip_queued == 0U));
}

void AudioWav_MarkQueued(void)
{
    if (clip_ready != 0U)
    {
        clip_queued = 1U;
    }
}

uint8_t AudioWav_GetClip(AudioWavClip *clip)
{
    if ((clip == NULL) || (clip_ready == 0U))
    {
        return 0U;
    }
    clip->samples = wav_samples;
    clip->sample_count = wav_sample_count;
    return 1U;
}

void AudioWav_Abort(void)
{
    capture_active = 0U;
    clip_ready = 0U;
    clip_queued = 0U;
    wav_sample_count = 0U;
}

void AudioWav_Release(void)
{
    memset(wav_samples, 0, sizeof(wav_samples));
    AudioWav_Abort();
}

#endif /* AUDIO_WAV_DUMP */
