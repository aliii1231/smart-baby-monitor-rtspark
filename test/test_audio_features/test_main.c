#include <unity.h>

#include "audio_features.h"

void setUp(void) {}
void tearDown(void) {}

/* Python reference used here: sum(x)/N and floor(sqrt(sum(x*x)/N));
 * expected values below are calculated directly from the literal vectors. */
void test_silence_has_zero_features(void)
{
    const int16_t samples[] = {0, 0, 0, 0};
    AudioFeatures features;
    TEST_ASSERT_EQUAL_UINT8(1U, AudioFeatures_Analyze(samples, 4U, &features));
    TEST_ASSERT_EQUAL_INT16(0, features.minimum);
    TEST_ASSERT_EQUAL_INT16(0, features.maximum);
    TEST_ASSERT_EQUAL_INT32(0, features.dc_mean);
    TEST_ASSERT_EQUAL_UINT32(0U, features.peak);
    TEST_ASSERT_EQUAL_UINT32(0U, features.rms);
    TEST_ASSERT_EQUAL_UINT32(0U, features.clip_count);
}

void test_dc_only_signal(void)
{
    const int16_t samples[] = {1234, 1234, 1234, 1234};
    AudioFeatures features;
    TEST_ASSERT_EQUAL_UINT8(1U, AudioFeatures_Analyze(samples, 4U, &features));
    TEST_ASSERT_EQUAL_INT32(1234, features.dc_mean);
    TEST_ASSERT_EQUAL_UINT32(1234U, features.peak);
    TEST_ASSERT_EQUAL_UINT32(1234U, features.rms);
}

void test_full_scale_square_wave(void)
{
    const int16_t samples[] = {32767, -32767, 32767, -32767};
    AudioFeatures features;
    TEST_ASSERT_EQUAL_UINT8(1U, AudioFeatures_Analyze(samples, 4U, &features));
    TEST_ASSERT_EQUAL_UINT32(32767U, features.peak);
    TEST_ASSERT_EQUAL_UINT32(32767U, features.rms);
    TEST_ASSERT_EQUAL_UINT32(2U, features.clip_count);
}

void test_quadrature_sine_rms_is_a_over_sqrt_two(void)
{
    const int16_t samples[] = {0, 1000, 0, -1000};
    AudioFeatures features;
    TEST_ASSERT_EQUAL_UINT8(1U, AudioFeatures_Analyze(samples, 4U, &features));
    TEST_ASSERT_EQUAL_INT32(0, features.dc_mean);
    TEST_ASSERT_EQUAL_UINT32(1000U, features.peak);
    /* Python: floor(sqrt((0^2+1000^2+0^2+(-1000)^2)/4)) = 707. */
    TEST_ASSERT_EQUAL_UINT32(707U, features.rms);
}

void test_negative_full_scale_peak_is_safe(void)
{
    const int16_t samples[] = {INT16_MIN, 0};
    AudioFeatures features;
    TEST_ASSERT_EQUAL_UINT8(1U, AudioFeatures_Analyze(samples, 2U, &features));
    TEST_ASSERT_EQUAL_UINT32(32768U, features.peak);
    TEST_ASSERT_EQUAL_UINT32(23170U, features.rms);
    TEST_ASSERT_EQUAL_UINT32(1U, features.clip_count);
}

void test_clipped_samples_are_counted(void)
{
    const int16_t samples[] = {INT16_MIN, -100, 0, 100, INT16_MAX};
    AudioFeatures features;
    TEST_ASSERT_EQUAL_UINT8(1U, AudioFeatures_Analyze(samples, 5U, &features));
    TEST_ASSERT_EQUAL_UINT32(2U, features.clip_count);
    TEST_ASSERT_EQUAL_UINT32(32768U, features.peak);
}

void test_incremental_features_remove_dc_before_peak_and_rms(void)
{
    const int16_t first_half[] = {100, 200};
    const int16_t second_half[] = {300, 400};
    AudioFeatureAccumulator accumulator;
    AudioFeatures features;
    AudioFeatureAccumulator_Reset(&accumulator);
    AudioFeatureAccumulator_Add(&accumulator, first_half, 2U);
    AudioFeatureAccumulator_Add(&accumulator, second_half, 2U);
    TEST_ASSERT_EQUAL_UINT8(1U,
        AudioFeatureAccumulator_Finish(&accumulator, &features));
    TEST_ASSERT_EQUAL_INT32(250, features.dc_mean);
    TEST_ASSERT_EQUAL_UINT32(150U, features.peak);
    /* Python: floor(sqrt(mean((-150,-50,50,150)^2))) = 111. */
    TEST_ASSERT_EQUAL_UINT32(111U, features.rms);
    TEST_ASSERT_EQUAL_UINT32(0U, features.clip_count);
}

void test_incremental_dc_only_window_has_zero_ac_features(void)
{
    const int16_t samples[] = {1000, 1000, 1000, 1000};
    AudioFeatureAccumulator accumulator;
    AudioFeatures features;
    AudioFeatureAccumulator_Reset(&accumulator);
    AudioFeatureAccumulator_Add(&accumulator, samples, 4U);
    TEST_ASSERT_EQUAL_UINT8(1U,
        AudioFeatureAccumulator_Finish(&accumulator, &features));
    TEST_ASSERT_EQUAL_INT32(1000, features.dc_mean);
    TEST_ASSERT_EQUAL_UINT32(0U, features.peak);
    TEST_ASSERT_EQUAL_UINT32(0U, features.rms);
}

void test_incremental_clipping_threshold_is_32700(void)
{
    const int16_t samples[] = {32699, -32699, 32700, -32700};
    AudioFeatureAccumulator accumulator;
    AudioFeatures features;
    AudioFeatureAccumulator_Reset(&accumulator);
    AudioFeatureAccumulator_Add(&accumulator, samples, 4U);
    TEST_ASSERT_EQUAL_UINT8(1U,
        AudioFeatureAccumulator_Finish(&accumulator, &features));
    TEST_ASSERT_EQUAL_UINT32(2U, features.clip_count);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_silence_has_zero_features);
    RUN_TEST(test_dc_only_signal);
    RUN_TEST(test_full_scale_square_wave);
    RUN_TEST(test_quadrature_sine_rms_is_a_over_sqrt_two);
    RUN_TEST(test_negative_full_scale_peak_is_safe);
    RUN_TEST(test_clipped_samples_are_counted);
    RUN_TEST(test_incremental_features_remove_dc_before_peak_and_rms);
    RUN_TEST(test_incremental_dc_only_window_has_zero_ac_features);
    RUN_TEST(test_incremental_clipping_threshold_is_32700);
    return UNITY_END();
}
