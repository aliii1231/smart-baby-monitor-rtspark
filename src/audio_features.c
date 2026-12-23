#include "audio_features.h"

#include <limits.h>
#include <stddef.h>

static uint32_t IntegerSqrt(uint64_t value)
{
    uint64_t bit = (uint64_t)1U << 62U;
    uint64_t result = 0U;
    while (bit > value)
    {
        bit >>= 2U;
    }
    while (bit != 0U)
    {
        if (value >= (result + bit))
        {
            value -= result + bit;
            result = (result >> 1U) + bit;
        }
        else
        {
            result >>= 1U;
        }
        bit >>= 2U;
    }
    return (uint32_t)result;
}

uint8_t AudioFeatures_Analyze(const int16_t *samples, size_t count,
                              AudioFeatures *features)
{
    if ((samples == NULL) || (features == NULL) || (count == 0U))
    {
        return 0U;
    }

    int64_t sum = 0;
    uint64_t square_sum = 0U;
    uint32_t peak = 0U;
    uint32_t clips = 0U;
    int16_t minimum = INT16_MAX;
    int16_t maximum = INT16_MIN;
    for (size_t i = 0U; i < count; ++i)
    {
        const int32_t sample = samples[i];
        sum += sample;
        const uint32_t magnitude = (sample < 0) ? (uint32_t)(-sample) :
                                                   (uint32_t)sample;
        if (magnitude > peak)
        {
            peak = magnitude;
        }
        if (samples[i] < minimum)
        {
            minimum = samples[i];
        }
        if (samples[i] > maximum)
        {
            maximum = samples[i];
        }
        if ((samples[i] == INT16_MIN) || (samples[i] == INT16_MAX))
        {
            ++clips;
        }
        square_sum += (uint64_t)(magnitude * magnitude);
    }

    features->minimum = minimum;
    features->maximum = maximum;
    features->dc_mean = (int32_t)(sum / (int64_t)count);
    features->peak = peak;
    features->rms = IntegerSqrt(square_sum / count);
    features->clip_count = clips;
    return 1U;
}

void AudioFeatureAccumulator_Reset(AudioFeatureAccumulator *accumulator)
{
    if (accumulator == NULL)
    {
        return;
    }
    accumulator->sum = 0;
    accumulator->square_sum = 0U;
    accumulator->count = 0U;
    accumulator->clip_count = 0U;
    accumulator->minimum = INT16_MAX;
    accumulator->maximum = INT16_MIN;
}

void AudioFeatureAccumulator_Add(AudioFeatureAccumulator *accumulator,
                                const int16_t *samples, size_t count)
{
    if ((accumulator == NULL) || (samples == NULL))
    {
        return;
    }
    for (size_t i = 0U; i < count; ++i)
    {
        const int32_t sample = samples[i];
        const uint32_t magnitude = (sample < 0) ? (uint32_t)(-sample) :
                                                   (uint32_t)sample;
        accumulator->sum += sample;
        accumulator->square_sum += (uint64_t)magnitude * magnitude;
        if (samples[i] < accumulator->minimum)
        {
            accumulator->minimum = samples[i];
        }
        if (samples[i] > accumulator->maximum)
        {
            accumulator->maximum = samples[i];
        }
        if (magnitude >= 32700U)
        {
            ++accumulator->clip_count;
        }
    }
    accumulator->count += (uint32_t)count;
}

uint8_t AudioFeatureAccumulator_Finish(
    const AudioFeatureAccumulator *accumulator, AudioFeatures *features)
{
    if ((accumulator == NULL) || (features == NULL) ||
        (accumulator->count == 0U))
    {
        return 0U;
    }

    const int64_t count = (int64_t)accumulator->count;
    const int64_t mean = accumulator->sum / count;
    const int64_t min_centered = (int64_t)accumulator->minimum - mean;
    const int64_t max_centered = (int64_t)accumulator->maximum - mean;
    const uint32_t min_peak = (uint32_t)((min_centered < 0) ?
                                          -min_centered : min_centered);
    const uint32_t max_peak = (uint32_t)((max_centered < 0) ?
                                          -max_centered : max_centered);
    const int64_t centered_sum = (int64_t)accumulator->square_sum -
                                 (2 * mean * accumulator->sum) +
                                 (count * mean * mean);

    features->minimum = accumulator->minimum;
    features->maximum = accumulator->maximum;
    features->dc_mean = (int32_t)mean;
    features->peak = (min_peak > max_peak) ? min_peak : max_peak;
    features->rms = IntegerSqrt((uint64_t)centered_sum / accumulator->count);
    features->clip_count = accumulator->clip_count;
    return 1U;
}
