#ifndef AUDIO_FEATURES_H
#define AUDIO_FEATURES_H

#include <stddef.h>
#include <stdint.h>

typedef struct
{
    int16_t minimum;
    int16_t maximum;
    int32_t dc_mean;
    uint32_t peak;
    uint32_t rms;
    uint32_t clip_count;
} AudioFeatures;

typedef struct
{
    int64_t sum;
    uint64_t square_sum;
    uint32_t count;
    uint32_t clip_count;
    int16_t minimum;
    int16_t maximum;
} AudioFeatureAccumulator;

uint8_t AudioFeatures_Analyze(const int16_t *samples, size_t count,
                              AudioFeatures *features);
void AudioFeatureAccumulator_Reset(AudioFeatureAccumulator *accumulator);
void AudioFeatureAccumulator_Add(AudioFeatureAccumulator *accumulator,
                                const int16_t *samples, size_t count);
/* peak and rms in the result are measured after subtracting integer dc_mean. */
uint8_t AudioFeatureAccumulator_Finish(
    const AudioFeatureAccumulator *accumulator, AudioFeatures *features);

#endif
