#include <unity.h>

#include "app_event_buffer.h"
#include "cry_inference_interface.h"

static uint32_t provider_calls;

void setUp(void) { provider_calls = 0U; }
void tearDown(void) {}

static int TestProvider(const int16_t *samples, size_t sample_count,
                        float *score, void *context)
{
    (void)context;
    if (samples == NULL || sample_count == 0U || score == NULL)
        return 0;
    ++provider_calls;
    *score = 0.75f;
    return 1;
}

void test_event_buffer_fifo_peek_and_acknowledge(void)
{
    AppEventBuffer buffer;
    AppEvent event;
    AppEventBuffer_Init(&buffer);
    TEST_ASSERT_EQUAL_UINT8(1U,
        AppEventBuffer_Push(&buffer, APP_EVENT_WIFI_STATE, 11U, 3));
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Peek(&buffer, &event));
    TEST_ASSERT_EQUAL_UINT32(0U, event.sequence);
    TEST_ASSERT_EQUAL_UINT32(11U, event.timestamp_ticks);
    TEST_ASSERT_EQUAL_INT32(3, event.value);
    TEST_ASSERT_EQUAL_UINT8(1U,
        AppEventBuffer_Acknowledge(&buffer, event.sequence));
    TEST_ASSERT_EQUAL_UINT8(0U, AppEventBuffer_Count(&buffer));
}

void test_event_buffer_overflow_keeps_latest_and_counts_drop(void)
{
    AppEventBuffer buffer;
    AppEvent event;
    AppEventBuffer_Init(&buffer);
    for (uint32_t i = 0U; i <= APP_EVENT_BUFFER_CAPACITY; ++i)
        TEST_ASSERT_EQUAL_UINT8(1U,
            AppEventBuffer_Push(&buffer, APP_EVENT_AHT21_STATUS, i,
                                (int32_t)i));
    TEST_ASSERT_EQUAL_UINT8(APP_EVENT_BUFFER_CAPACITY,
                            AppEventBuffer_Count(&buffer));
    TEST_ASSERT_EQUAL_UINT32(1U, AppEventBuffer_Dropped(&buffer));
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Peek(&buffer, &event));
    TEST_ASSERT_EQUAL_UINT32(1U, event.sequence);
    TEST_ASSERT_EQUAL_UINT32(1U, event.timestamp_ticks);
}

void test_event_buffer_acknowledge_requires_expected_sequence(void)
{
    AppEventBuffer buffer;
    AppEvent event;
    AppEventBuffer_Init(&buffer);
    TEST_ASSERT_EQUAL_UINT8(1U,
        AppEventBuffer_Push(&buffer, APP_EVENT_WIFI_STATE, 1U, 2));
    TEST_ASSERT_EQUAL_UINT8(0U, AppEventBuffer_Acknowledge(&buffer, 9U));
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Peek(&buffer, &event));
    TEST_ASSERT_EQUAL_UINT32(0U, event.sequence);
    TEST_ASSERT_EQUAL_UINT8(1U, AppEventBuffer_Acknowledge(&buffer, 0U));
    TEST_ASSERT_EQUAL_UINT8(0U, AppEventBuffer_Count(&buffer));
}

void test_unconfigured_inference_is_disabled_and_cannot_alert(void)
{
    CryInferenceInterface inference;
    const int16_t samples[] = {0, 1};
    float score = 9.0f;
    CryInference_Init(&inference, NULL, NULL, 1U);
    TEST_ASSERT_EQUAL(CRY_INFERENCE_DISABLED,
        CryInference_Run(&inference, samples, 2U, &score));
    TEST_ASSERT_EQUAL_FLOAT(9.0f, score);
    TEST_ASSERT_EQUAL_UINT8(0U,
        CryInference_AlertAllowed(&inference, CRY_INFERENCE_OK, 1U));
}

void test_unapproved_provider_is_not_called_and_cannot_alert(void)
{
    CryInferenceInterface inference;
    const int16_t samples[] = {0, 1};
    float score = 9.0f;
    CryInference_Init(&inference, TestProvider, NULL, 0U);
    TEST_ASSERT_EQUAL(CRY_INFERENCE_PENDING_APPROVAL,
        CryInference_Run(&inference, samples, 2U, &score));
    TEST_ASSERT_EQUAL_UINT32(0U, provider_calls);
    TEST_ASSERT_EQUAL_FLOAT(9.0f, score);
    TEST_ASSERT_EQUAL_UINT8(0U,
        CryInference_AlertAllowed(&inference,
                                  CRY_INFERENCE_PENDING_APPROVAL, 1U));
}

void test_approved_provider_requires_valid_inference_and_confirmed_decision(void)
{
    CryInferenceInterface inference;
    const int16_t samples[] = {0, 1};
    float score = 0.0f;
    CryInference_Init(&inference, TestProvider, NULL, 1U);
    CryInferenceStatus status =
        CryInference_Run(&inference, samples, 2U, &score);
    TEST_ASSERT_EQUAL(CRY_INFERENCE_OK, status);
    TEST_ASSERT_EQUAL_FLOAT(0.75f, score);
    TEST_ASSERT_EQUAL_UINT32(1U, provider_calls);
    TEST_ASSERT_EQUAL_UINT8(0U,
        CryInference_AlertAllowed(&inference, status, 0U));
    TEST_ASSERT_EQUAL_UINT8(0U,
        CryInference_AlertAllowed(&inference,
                                  CRY_INFERENCE_PROVIDER_ERROR, 1U));
    TEST_ASSERT_EQUAL_UINT8(1U,
        CryInference_AlertAllowed(&inference, status, 1U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_event_buffer_fifo_peek_and_acknowledge);
    RUN_TEST(test_event_buffer_overflow_keeps_latest_and_counts_drop);
    RUN_TEST(test_event_buffer_acknowledge_requires_expected_sequence);
    RUN_TEST(test_unconfigured_inference_is_disabled_and_cannot_alert);
    RUN_TEST(test_unapproved_provider_is_not_called_and_cannot_alert);
    RUN_TEST(test_approved_provider_requires_valid_inference_and_confirmed_decision);
    return UNITY_END();
}
