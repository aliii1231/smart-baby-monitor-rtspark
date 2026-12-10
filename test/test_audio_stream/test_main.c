#include <unity.h>

#include "audio_stream.h"

void setUp(void) {}
void tearDown(void) {}

static int16_t block[AUDIO_STREAM_BLOCK_SAMPLES];

static void AddBlocks(AudioStream *stream, uint16_t count)
{
    for (uint16_t sequence = 0U; sequence < count; ++sequence)
    {
        TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                          AudioStream_AddBlock(stream, sequence, block,
                                               AUDIO_STREAM_BLOCK_SAMPLES));
    }
}

static void test_exact_capture_completes_after_200_ordered_blocks(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    AddBlocks(&stream, AUDIO_STREAM_BLOCK_COUNT);
    TEST_ASSERT_EQUAL_UINT16(AUDIO_STREAM_BLOCK_COUNT, stream.next_sequence);
    TEST_ASSERT_EQUAL_UINT32(AUDIO_STREAM_TOTAL_SAMPLES,
                             stream.samples_received);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_Complete(&stream,
                                           AUDIO_STREAM_TOTAL_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_COMPLETE, stream.state);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_NONE, stream.abort_reason);
}

static void test_rejects_missing_first_block(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OUT_OF_ORDER,
                      AudioStream_AddBlock(&stream, 1U, block,
                                           AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_ABORTED, stream.state);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_MISSING_BLOCK, stream.abort_reason);
    TEST_ASSERT_EQUAL_UINT32(0U, stream.samples_received);
}

static void test_rejects_duplicate_blocks(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_AddBlock(&stream, 0U, block,
                                           AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_DUPLICATE_BLOCK,
                      AudioStream_AddBlock(&stream, 0U, block,
                                           AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_DUPLICATE_BLOCK, stream.abort_reason);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    AddBlocks(&stream, 2U);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_DUPLICATE_BLOCK,
                      AudioStream_AddBlock(&stream, 0U, block,
                                           AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_DUPLICATE_BLOCK, stream.abort_reason);
}

static void test_rejects_oversized_and_short_blocks(void)
{
    AudioStream stream;
    int16_t oversized[AUDIO_STREAM_BLOCK_SAMPLES + 1U] = {0};
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_BLOCK_TOO_LARGE,
                      AudioStream_AddBlock(&stream, 0U, oversized,
                                           AUDIO_STREAM_BLOCK_SAMPLES + 1U));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_BLOCK_TOO_LARGE,
                     stream.abort_reason);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_BLOCK_SIZE_MISMATCH,
                      AudioStream_AddBlock(&stream, 0U, block,
                                           AUDIO_STREAM_BLOCK_SAMPLES - 1U));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_BLOCK_SIZE_MISMATCH,
                     stream.abort_reason);
}

static void test_rejects_null_block_data(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_INVALID_ARGUMENT,
                      AudioStream_AddBlock(&stream, 0U, NULL,
                                           AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_ABORTED, stream.state);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_INVALID_BLOCK, stream.abort_reason);
}

static void test_rejects_null_state_and_invalid_abort_reason(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_INVALID_ARGUMENT,
                      AudioStream_Init(NULL));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_INVALID_ARGUMENT,
                      AudioStream_Abort(&stream, AUDIO_STREAM_ABORT_NONE));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_ACTIVE, stream.state);
}

static void test_accepts_transport_abort_reasons(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_Abort(&stream,
                                        AUDIO_STREAM_ABORT_SERIAL_ERROR));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_SERIAL_ERROR, stream.abort_reason);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_Abort(&stream,
                                        AUDIO_STREAM_ABORT_TRANSMIT_SEQUENCE));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_TRANSMIT_SEQUENCE,
                      stream.abort_reason);
}

static void test_rejects_too_many_blocks(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    AddBlocks(&stream, AUDIO_STREAM_BLOCK_COUNT);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_TOO_MANY_BLOCKS,
                      AudioStream_AddBlock(&stream, AUDIO_STREAM_BLOCK_COUNT,
                                           block, AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_TOO_MANY_BLOCKS, stream.abort_reason);
}

static void test_incomplete_capture_aborts_on_completion(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    AddBlocks(&stream, AUDIO_STREAM_BLOCK_COUNT - 1U);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_INCOMPLETE_CAPTURE,
                      AudioStream_Complete(&stream,
                          AUDIO_STREAM_TOTAL_SAMPLES - AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_ABORTED, stream.state);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_INCOMPLETE_CAPTURE,
                      stream.abort_reason);
}

static void test_sample_count_mismatch_aborts_complete_block_sequence(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    AddBlocks(&stream, AUDIO_STREAM_BLOCK_COUNT);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_SAMPLE_COUNT_MISMATCH,
                      AudioStream_Complete(&stream,
                                           AUDIO_STREAM_TOTAL_SAMPLES - 1U));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_ABORTED, stream.state);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_SAMPLE_COUNT_MISMATCH,
                      stream.abort_reason);
}

static void test_queue_overflow_and_dma_overrun_abort_terminally(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_Abort(&stream,
                                        AUDIO_STREAM_ABORT_QUEUE_OVERFLOW));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_ABORTED, stream.state);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_QUEUE_OVERFLOW, stream.abort_reason);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_ABORTED,
                      AudioStream_Complete(&stream,
                                           AUDIO_STREAM_TOTAL_SAMPLES));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_ABORTED, stream.state);

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_Abort(&stream,
                                        AUDIO_STREAM_ABORT_DMA_OVERRUN));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_DMA_OVERRUN, stream.abort_reason);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_INVALID_STATE,
                      AudioStream_Abort(&stream, AUDIO_STREAM_ABORT_CANCELLED));
}

static void test_complete_state_cannot_be_overwritten_by_abort(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    AddBlocks(&stream, AUDIO_STREAM_BLOCK_COUNT);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_Complete(&stream,
                                           AUDIO_STREAM_TOTAL_SAMPLES));

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_INVALID_STATE,
                      AudioStream_Abort(&stream,
                                        AUDIO_STREAM_ABORT_DMA_OVERRUN));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_STATE_COMPLETE, stream.state);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_NONE, stream.abort_reason);
}

static void test_rejects_out_of_order_block_and_missing_sequence(void)
{
    AudioStream stream;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Init(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK, AudioStream_Begin(&stream));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OK,
                      AudioStream_AddBlock(&stream, 0U, block,
                                           AUDIO_STREAM_BLOCK_SAMPLES));

    TEST_ASSERT_EQUAL(AUDIO_STREAM_RESULT_OUT_OF_ORDER,
                      AudioStream_AddBlock(&stream, 2U, block,
                                           AUDIO_STREAM_BLOCK_SAMPLES));
    TEST_ASSERT_EQUAL_UINT16(1U, stream.next_sequence);
    TEST_ASSERT_EQUAL_UINT32(AUDIO_STREAM_BLOCK_SAMPLES,
                             stream.samples_received);
    TEST_ASSERT_EQUAL(AUDIO_STREAM_ABORT_MISSING_BLOCK, stream.abort_reason);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_exact_capture_completes_after_200_ordered_blocks);
    RUN_TEST(test_rejects_missing_first_block);
    RUN_TEST(test_rejects_duplicate_blocks);
    RUN_TEST(test_rejects_oversized_and_short_blocks);
    RUN_TEST(test_rejects_null_block_data);
    RUN_TEST(test_rejects_null_state_and_invalid_abort_reason);
    RUN_TEST(test_accepts_transport_abort_reasons);
    RUN_TEST(test_rejects_too_many_blocks);
    RUN_TEST(test_incomplete_capture_aborts_on_completion);
    RUN_TEST(test_sample_count_mismatch_aborts_complete_block_sequence);
    RUN_TEST(test_queue_overflow_and_dma_overrun_abort_terminally);
    RUN_TEST(test_complete_state_cannot_be_overwritten_by_abort);
    RUN_TEST(test_rejects_out_of_order_block_and_missing_sequence);
    return UNITY_END();
}
