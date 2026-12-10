#include <unity.h>

#include "audio_stream_queue.h"

void setUp(void) {}
void tearDown(void) {}

static int16_t samples[AUDIO_STREAM_BLOCK_SAMPLES];

static void FillSamples(int16_t value)
{
    for (uint16_t index = 0U; index < AUDIO_STREAM_BLOCK_SAMPLES; ++index)
    {
        samples[index] = (int16_t)(value + (int16_t)index);
    }
}

static void test_queue_preserves_data_until_consumer_releases(void)
{
    AudioStreamBlockQueue queue;
    AudioStreamBlock *reserved;
    const AudioStreamBlock *read_block;
    AudioStreamBlockQueue_Init(&queue);
    FillSamples(-40);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Reserve(&queue, &reserved));
    reserved->sequence = 7U;
    reserved->sample_count = AUDIO_STREAM_BLOCK_SAMPLES;
    for (uint16_t index = 0U; index < AUDIO_STREAM_BLOCK_SAMPLES; ++index)
    {
        reserved->samples[index] = samples[index];
    }
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Commit(&queue, reserved));

    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Peek(&queue, &read_block));
    TEST_ASSERT_EQUAL_UINT16(7U, read_block->sequence);
    TEST_ASSERT_EQUAL_INT16(-40, read_block->samples[0]);
    TEST_ASSERT_EQUAL_INT16(119, read_block->samples[159]);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Reserve(&queue, &reserved));
    TEST_ASSERT_EQUAL_PTR(read_block, &queue.blocks[queue.tail]);
    TEST_ASSERT_EQUAL_INT16(-40, read_block->samples[0]);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Cancel(&queue, reserved));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Release(&queue));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_EMPTY,
                      AudioStreamBlockQueue_Peek(&queue, &read_block));
}

static void test_queue_is_bounded_and_can_cancel_a_reserved_slot(void)
{
    AudioStreamBlockQueue queue;
    AudioStreamBlock *reserved[AUDIO_STREAM_QUEUE_CAPACITY];
    AudioStreamBlock *extra = NULL;
    AudioStreamBlockQueue_Init(&queue);

    for (uint8_t index = 0U; index < AUDIO_STREAM_QUEUE_CAPACITY; ++index)
    {
        TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                          AudioStreamBlockQueue_Reserve(&queue,
                                                       &reserved[index]));
        reserved[index]->sequence = index;
        TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                          AudioStreamBlockQueue_Commit(&queue,
                                                       reserved[index]));
    }
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_FULL,
                      AudioStreamBlockQueue_Reserve(&queue, &extra));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Release(&queue));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Reserve(&queue, &extra));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Cancel(&queue, extra));
}

static void test_queue_rejects_invalid_ownership_operations(void)
{
    AudioStreamBlockQueue queue;
    AudioStreamBlock *reserved;
    const AudioStreamBlock *read_block = NULL;
    AudioStreamBlockQueue_Init(&queue);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_EMPTY,
                      AudioStreamBlockQueue_Release(&queue));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_EMPTY,
                      AudioStreamBlockQueue_Peek(&queue, &read_block));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Reserve(&queue, &reserved));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_INVALID_STATE,
                      AudioStreamBlockQueue_Clear(&queue));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_OK,
                      AudioStreamBlockQueue_Cancel(&queue, reserved));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_INVALID_ARGUMENT,
                      AudioStreamBlockQueue_Reserve(NULL, &reserved));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_QUEUE_INVALID_ARGUMENT,
                      AudioStreamBlockQueue_Reserve(&queue, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_queue_preserves_data_until_consumer_releases);
    RUN_TEST(test_queue_is_bounded_and_can_cancel_a_reserved_slot);
    RUN_TEST(test_queue_rejects_invalid_ownership_operations);
    return UNITY_END();
}
