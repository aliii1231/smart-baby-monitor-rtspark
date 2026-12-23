#ifndef AUDIO_WAV_H
#define AUDIO_WAV_H

#include "FreeRTOS.h"
#include "task.h"
#include "audio_stream.h"
#include "audio_stream_queue.h"

#include <stdint.h>

typedef struct
{
    AudioStreamState state;
    AudioStreamAbortReason abort_reason;
    uint32_t samples_received;
    uint16_t next_sequence;
} AudioWavStatus;

void AudioWav_Init(TaskHandle_t consumer_task);
uint8_t AudioWav_PollButtonPress(void);
uint8_t AudioWav_RequestStart(void);
uint8_t AudioWav_TakeStartRequest(void);
uint8_t AudioWav_IsBusy(void);
uint8_t AudioWav_IsRecording(void);
uint8_t AudioWav_Start(void);
uint8_t AudioWav_AppendHalf(const int16_t *interleaved_stereo);
void AudioWav_CheckTimeout(TickType_t now);
void AudioWav_Abort(AudioStreamAbortReason reason);
void AudioWav_GetStatus(AudioWavStatus *status);
AudioStreamQueueResult AudioWav_PeekBlock(const AudioStreamBlock **block);
AudioStreamQueueResult AudioWav_ReleaseBlock(void);
void AudioWav_DiscardQueuedBlocks(void);
void AudioWav_Release(void);

#endif
