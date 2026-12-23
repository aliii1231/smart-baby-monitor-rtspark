#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP

#include "audio_wav.h"

#include "audio_capture.h"
#include "FreeRTOS.h"
#include "stm32f4xx_hal.h"
#include "task.h"

#include <stddef.h>
#include <string.h>

#define AUDIO_WAV_SAMPLE_RATE             16000U
#define AUDIO_WAV_BUTTON_DEBOUNCE         pdMS_TO_TICKS(30U)
#define AUDIO_WAV_CAPTURE_TIMEOUT_TICKS   pdMS_TO_TICKS(3000U)

static AudioStream audio_stream;
static AudioStreamBlockQueue audio_queue;
static TaskHandle_t consumer_task;
static TickType_t capture_started_tick;
static TickType_t button_candidate_since;
static uint8_t button_initialized;
static uint8_t button_candidate_pressed;
static uint8_t button_stable_pressed;
static uint8_t button_armed;
static uint8_t start_requested;

static uint8_t ReadButtonPressed(void)
{
    return (uint8_t)(HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_4) == GPIO_PIN_RESET);
}

static void NotifyConsumer(void)
{
    if (consumer_task != NULL)
    {
        (void)xTaskNotify(consumer_task, 1UL, eSetBits);
    }
}

void AudioWav_Init(TaskHandle_t task_handle)
{
#if !defined(PHASE6_APP_INTEGRATION) || !PHASE6_APP_INTEGRATION
    __HAL_RCC_GPIOC_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_4;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOC, &gpio);
#endif

    consumer_task = task_handle;
    AudioStreamBlockQueue_Init(&audio_queue);
    (void)AudioStream_Init(&audio_stream);
#if !defined(PHASE6_APP_INTEGRATION) || !PHASE6_APP_INTEGRATION
    button_candidate_pressed = ReadButtonPressed();
    button_stable_pressed = button_candidate_pressed;
    button_candidate_since = xTaskGetTickCount();
    button_armed = (uint8_t)(button_stable_pressed == 0U);
    button_initialized = 1U;
#else
    button_initialized = 0U;
#endif
    start_requested = 0U;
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

uint8_t AudioWav_RequestStart(void)
{
    uint8_t accepted = 0U;
    taskENTER_CRITICAL();
    if (consumer_task != NULL &&
        audio_stream.state == AUDIO_STREAM_STATE_IDLE)
    {
        start_requested = 1U;
        accepted = 1U;
    }
    taskEXIT_CRITICAL();
    return accepted;
}

uint8_t AudioWav_TakeStartRequest(void)
{
    uint8_t requested;
    taskENTER_CRITICAL();
    requested = start_requested;
    start_requested = 0U;
    taskEXIT_CRITICAL();
    return requested;
}

uint8_t AudioWav_IsBusy(void)
{
    uint8_t busy;
    taskENTER_CRITICAL();
    busy = (uint8_t)(audio_stream.state != AUDIO_STREAM_STATE_IDLE);
    taskEXIT_CRITICAL();
    return busy;
}

uint8_t AudioWav_IsRecording(void)
{
    uint8_t recording;
    taskENTER_CRITICAL();
    recording = (uint8_t)(audio_stream.state == AUDIO_STREAM_STATE_ACTIVE);
    taskEXIT_CRITICAL();
    return recording;
}

uint8_t AudioWav_Start(void)
{
    uint8_t started = 0U;
    taskENTER_CRITICAL();
    if ((consumer_task != NULL) &&
        (audio_stream.state == AUDIO_STREAM_STATE_IDLE) &&
        (AudioStreamBlockQueue_Clear(&audio_queue) == AUDIO_STREAM_QUEUE_OK) &&
        (AudioStream_Begin(&audio_stream) == AUDIO_STREAM_RESULT_OK))
    {
        capture_started_tick = xTaskGetTickCount();
        started = 1U;
    }
    taskEXIT_CRITICAL();

    if (started != 0U)
    {
        NotifyConsumer();
    }
    return started;
}

uint8_t AudioWav_AppendHalf(const int16_t *interleaved_stereo)
{
    uint8_t accepted = 0U;
    taskENTER_CRITICAL();
    if (audio_stream.state == AUDIO_STREAM_STATE_ACTIVE)
    {
        AudioStreamBlock *block = NULL;
        const AudioStreamQueueResult reserve_result =
            AudioStreamBlockQueue_Reserve(&audio_queue, &block);
        if (reserve_result != AUDIO_STREAM_QUEUE_OK)
        {
            (void)AudioStream_Abort(&audio_stream,
                                    (reserve_result == AUDIO_STREAM_QUEUE_FULL) ?
                                    AUDIO_STREAM_ABORT_QUEUE_OVERFLOW :
                                    AUDIO_STREAM_ABORT_INVALID_STATE);
        }
        else
        {
            const uint16_t sequence = audio_stream.next_sequence;
            const AudioStreamResult block_result = AudioStream_AddBlock(
                &audio_stream, sequence, interleaved_stereo,
                AUDIO_STREAM_BLOCK_SAMPLES);
            if (block_result != AUDIO_STREAM_RESULT_OK)
            {
                (void)AudioStreamBlockQueue_Cancel(&audio_queue, block);
            }
            else
            {
                block->sequence = sequence;
                block->sample_count = AUDIO_STREAM_BLOCK_SAMPLES;
                for (uint32_t frame = 0U;
                     frame < AUDIO_DMA_FRAMES_PER_HALF; ++frame)
                {
                    block->samples[frame] = interleaved_stereo[2U * frame];
                }

                if (AudioStreamBlockQueue_Commit(&audio_queue, block) !=
                    AUDIO_STREAM_QUEUE_OK)
                {
                    (void)AudioStreamBlockQueue_Cancel(&audio_queue, block);
                    (void)AudioStream_Abort(
                        &audio_stream, AUDIO_STREAM_ABORT_QUEUE_OVERFLOW);
                }
                else if (audio_stream.next_sequence ==
                         AUDIO_STREAM_BLOCK_COUNT)
                {
                    if (AudioStream_Complete(
                            &audio_stream, audio_stream.samples_received) !=
                        AUDIO_STREAM_RESULT_OK)
                    {
                        accepted = 0U;
                    }
                    else
                    {
                        accepted = 1U;
                    }
                }
                else
                {
                    accepted = 1U;
                }
            }
        }
    }
    taskEXIT_CRITICAL();

    if ((accepted != 0U) || (AudioWav_IsBusy() != 0U))
    {
        NotifyConsumer();
    }
    return accepted;
}

void AudioWav_CheckTimeout(TickType_t now)
{
    uint8_t timed_out = 0U;
    taskENTER_CRITICAL();
    if ((audio_stream.state == AUDIO_STREAM_STATE_ACTIVE) &&
        ((now - capture_started_tick) >= AUDIO_WAV_CAPTURE_TIMEOUT_TICKS))
    {
        (void)AudioStream_Abort(&audio_stream,
                                AUDIO_STREAM_ABORT_INCOMPLETE_CAPTURE);
        timed_out = 1U;
    }
    taskEXIT_CRITICAL();

    if (timed_out != 0U)
    {
        NotifyConsumer();
    }
}

void AudioWav_Abort(AudioStreamAbortReason reason)
{
    uint8_t aborted = 0U;
    taskENTER_CRITICAL();
    if ((audio_stream.state == AUDIO_STREAM_STATE_ACTIVE) &&
        (AudioStream_Abort(&audio_stream, reason) == AUDIO_STREAM_RESULT_OK))
    {
        aborted = 1U;
    }
    taskEXIT_CRITICAL();

    if (aborted != 0U)
    {
        NotifyConsumer();
    }
}

void AudioWav_GetStatus(AudioWavStatus *status)
{
    if (status == NULL)
    {
        return;
    }

    taskENTER_CRITICAL();
    status->state = audio_stream.state;
    status->abort_reason = audio_stream.abort_reason;
    status->samples_received = audio_stream.samples_received;
    status->next_sequence = audio_stream.next_sequence;
    taskEXIT_CRITICAL();
}

AudioStreamQueueResult AudioWav_PeekBlock(const AudioStreamBlock **block)
{
    AudioStreamQueueResult result;
    taskENTER_CRITICAL();
    result = AudioStreamBlockQueue_Peek(&audio_queue, block);
    taskEXIT_CRITICAL();
    return result;
}

AudioStreamQueueResult AudioWav_ReleaseBlock(void)
{
    AudioStreamQueueResult result;
    taskENTER_CRITICAL();
    result = AudioStreamBlockQueue_Release(&audio_queue);
    taskEXIT_CRITICAL();
    return result;
}

void AudioWav_DiscardQueuedBlocks(void)
{
    taskENTER_CRITICAL();
    while (AudioStreamBlockQueue_Release(&audio_queue) ==
           AUDIO_STREAM_QUEUE_OK)
    {
    }
    taskEXIT_CRITICAL();
}

void AudioWav_Release(void)
{
    taskENTER_CRITICAL();
    if (audio_stream.state == AUDIO_STREAM_STATE_ACTIVE)
    {
        taskEXIT_CRITICAL();
        return;
    }
    taskEXIT_CRITICAL();

    memset(audio_queue.blocks, 0, sizeof(audio_queue.blocks));

    taskENTER_CRITICAL();
    AudioStreamBlockQueue_Init(&audio_queue);
    (void)AudioStream_Init(&audio_stream);
    taskEXIT_CRITICAL();
}

#endif /* AUDIO_WAV_DUMP */
