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

uint8_t AudioFeatures_Analyze(const int16_t *samples, size_t count,
                              AudioFeatures *features);

#endif
