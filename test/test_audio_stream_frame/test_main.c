#include <unity.h>

#include "audio_stream_frame.h"

#include <string.h>

void setUp(void) {}
void tearDown(void) {}

static uint8_t frame_buffer[AUDIO_STREAM_FRAME_MAX_SIZE];

static void test_crc32_matches_standard_check_value(void)
{
    static const uint8_t check[] = "123456789";
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926UL,
                             AudioStreamFrame_Crc32(check,
                                                    sizeof(check) - 1U));
}

static void test_begin_record_encodes_stream_dimensions(void)
{
    AudioStreamFrame frame = {
        .type = AUDIO_STREAM_RECORD_BEGIN,
        .sequence = 0U,
        .sample_count = 0U,
        .samples = NULL,
        .abort_reason = AUDIO_STREAM_ABORT_NONE
    };
    size_t encoded_size = 0U;

    TEST_ASSERT_EQUAL(AUDIO_STREAM_FRAME_OK,
                      AudioStreamFrame_Encode(&frame, frame_buffer,
                                              sizeof(frame_buffer),
                                              &encoded_size));
    TEST_ASSERT_EQUAL_UINT32(28U, encoded_size);
    TEST_ASSERT_EQUAL_MEMORY("AS2F", frame_buffer, 4U);
    TEST_ASSERT_EQUAL_UINT8(1U, frame_buffer[4]);
    TEST_ASSERT_EQUAL_UINT8(AUDIO_STREAM_RECORD_BEGIN, frame_buffer[5]);
    TEST_ASSERT_EQUAL_UINT16(AUDIO_STREAM_TOTAL_SAMPLES,
                             (uint16_t)(frame_buffer[16] |
                                        ((uint16_t)frame_buffer[17] << 8U) |
                                        ((uint16_t)frame_buffer[18] << 16U) |
                                        ((uint16_t)frame_buffer[19] << 24U)));
    TEST_ASSERT_EQUAL_UINT16(AUDIO_STREAM_BLOCK_SAMPLES,
                             (uint16_t)(frame_buffer[20] |
                                        ((uint16_t)frame_buffer[21] << 8U)));
    TEST_ASSERT_EQUAL_UINT16(AUDIO_STREAM_BLOCK_COUNT,
                             (uint16_t)(frame_buffer[22] |
                                        ((uint16_t)frame_buffer[23] << 8U)));
}

static void test_block_record_encodes_signed_pcm_as_little_endian(void)
{
    int16_t samples[AUDIO_STREAM_BLOCK_SAMPLES] = {0};
    AudioStreamFrame frame = {
        .type = AUDIO_STREAM_RECORD_BLOCK,
        .sequence = 199U,
        .sample_count = AUDIO_STREAM_BLOCK_SAMPLES,
        .samples = samples,
        .abort_reason = AUDIO_STREAM_ABORT_NONE
    };
    size_t encoded_size = 0U;
    samples[0] = -2;
    samples[159] = (int16_t)0x1234;

    TEST_ASSERT_EQUAL(AUDIO_STREAM_FRAME_OK,
                      AudioStreamFrame_Encode(&frame, frame_buffer,
                                              sizeof(frame_buffer),
                                              &encoded_size));
    TEST_ASSERT_EQUAL_UINT32(AUDIO_STREAM_FRAME_MAX_SIZE, encoded_size);
    TEST_ASSERT_EQUAL_UINT8(199U, frame_buffer[6]);
    TEST_ASSERT_EQUAL_UINT8(0U, frame_buffer[7]);
    TEST_ASSERT_EQUAL_UINT8(0xFEU, frame_buffer[16]);
    TEST_ASSERT_EQUAL_UINT8(0xFFU, frame_buffer[17]);
    TEST_ASSERT_EQUAL_UINT8(0x34U, frame_buffer[334]);
    TEST_ASSERT_EQUAL_UINT8(0x12U, frame_buffer[335]);
}

static void test_complete_and_abort_records_have_exact_control_fields(void)
{
    AudioStreamFrame frame = {
        .type = AUDIO_STREAM_RECORD_COMPLETE,
        .sequence = AUDIO_STREAM_BLOCK_COUNT,
        .sample_count = AUDIO_STREAM_TOTAL_SAMPLES,
        .samples = NULL,
        .abort_reason = AUDIO_STREAM_ABORT_NONE
    };
    size_t encoded_size = 0U;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_FRAME_OK,
                      AudioStreamFrame_Encode(&frame, frame_buffer,
                                              sizeof(frame_buffer),
                                              &encoded_size));
    TEST_ASSERT_EQUAL_UINT32(AUDIO_STREAM_FRAME_HEADER_SIZE, encoded_size);
    TEST_ASSERT_EQUAL_UINT8(AUDIO_STREAM_RECORD_COMPLETE, frame_buffer[5]);

    frame.type = AUDIO_STREAM_RECORD_ABORT;
    frame.sequence = 4U;
    frame.sample_count = 640U;
    frame.abort_reason = AUDIO_STREAM_ABORT_DMA_OVERRUN;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_FRAME_OK,
                      AudioStreamFrame_Encode(&frame, frame_buffer,
                                              sizeof(frame_buffer),
                                              &encoded_size));
    TEST_ASSERT_EQUAL_UINT32(AUDIO_STREAM_FRAME_HEADER_SIZE + 2U,
                             encoded_size);
    TEST_ASSERT_EQUAL_UINT8(AUDIO_STREAM_RECORD_ABORT, frame_buffer[5]);
    TEST_ASSERT_EQUAL_UINT8(AUDIO_STREAM_ABORT_DMA_OVERRUN,
                            frame_buffer[16]);
}

static void test_invalid_records_and_small_output_fail_without_partial_frame(void)
{
    AudioStreamFrame frame = {
        .type = AUDIO_STREAM_RECORD_BLOCK,
        .sequence = AUDIO_STREAM_BLOCK_COUNT,
        .sample_count = AUDIO_STREAM_BLOCK_SAMPLES,
        .samples = (const int16_t *)frame_buffer,
        .abort_reason = AUDIO_STREAM_ABORT_NONE
    };
    size_t encoded_size = 99U;
    memset(frame_buffer, 0xA5, sizeof(frame_buffer));
    TEST_ASSERT_EQUAL(AUDIO_STREAM_FRAME_INVALID_RECORD,
                      AudioStreamFrame_Encode(&frame, frame_buffer,
                                              sizeof(frame_buffer),
                                              &encoded_size));
    TEST_ASSERT_EQUAL_UINT32(0U, encoded_size);
    TEST_ASSERT_EQUAL_HEX8(0xA5U, frame_buffer[0]);

    frame.type = AUDIO_STREAM_RECORD_BEGIN;
    frame.sequence = 0U;
    frame.sample_count = 0U;
    TEST_ASSERT_EQUAL(AUDIO_STREAM_FRAME_BUFFER_TOO_SMALL,
                      AudioStreamFrame_Encode(&frame, frame_buffer, 27U,
                                              &encoded_size));
    TEST_ASSERT_EQUAL_UINT32(0U, encoded_size);
    TEST_ASSERT_EQUAL_HEX8(0xA5U, frame_buffer[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_crc32_matches_standard_check_value);
    RUN_TEST(test_begin_record_encodes_stream_dimensions);
    RUN_TEST(test_block_record_encodes_signed_pcm_as_little_endian);
    RUN_TEST(test_complete_and_abort_records_have_exact_control_fields);
    RUN_TEST(test_invalid_records_and_small_output_fail_without_partial_frame);
    return UNITY_END();
}
