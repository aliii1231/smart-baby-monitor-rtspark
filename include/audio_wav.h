#ifndef AUDIO_WAV_H
#define AUDIO_WAV_H

#include <stdint.h>

typedef struct
{
    const int16_t *samples;
    uint32_t sample_count;
} AudioWavClip;

void AudioWav_Init(void);
uint8_t AudioWav_PollButtonPress(void);
uint8_t AudioWav_IsBusy(void);
uint8_t AudioWav_IsRecording(void);
void AudioWav_Start(void);
uint8_t AudioWav_AppendHalf(const int16_t *interleaved_stereo);
uint8_t AudioWav_QueuePending(void);
void AudioWav_MarkQueued(void);
uint8_t AudioWav_GetClip(AudioWavClip *clip);
void AudioWav_Abort(void);
void AudioWav_Release(void);

#endif
