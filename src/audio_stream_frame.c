#include "audio_stream_frame.h"

#include <stddef.h>

#define AUDIO_STREAM_PROTOCOL_VERSION 1U
#define AUDIO_STREAM_BEGIN_PAYLOAD_SIZE 12U
#define AUDIO_STREAM_ABORT_PAYLOAD_SIZE 2U

static void WriteLe16(uint8_t *destination, uint16_t value)
{
    destination[0] = (uint8_t)(value & 0xFFU);
    destination[1] = (uint8_t)(value >> 8U);
}

static void WriteLe32(uint8_t *destination, uint32_t value)
{
    destination[0] = (uint8_t)(value & 0xFFU);
    destination[1] = (uint8_t)((value >> 8U) & 0xFFU);
    destination[2] = (uint8_t)((value >> 16U) & 0xFFU);
    destination[3] = (uint8_t)(value >> 24U);
}

static uint32_t Crc32Update(uint32_t crc, const uint8_t *data, size_t length)
{
    for (size_t index = 0U; index < length; ++index)
    {
        crc ^= data[index];
        for (uint8_t bit = 0U; bit < 8U; ++bit)
        {
            const uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1U) ^ (0xEDB88320UL & mask);
        }
    }
    return crc;
}

uint32_t AudioStreamFrame_Crc32(const uint8_t *data, size_t length)
{
    if ((data == NULL) && (length != 0U))
    {
        return 0U;
    }
    return Crc32Update(0xFFFFFFFFUL, data, length) ^ 0xFFFFFFFFUL;
}

AudioStreamFrameResult AudioStreamFrame_Encode(
    const AudioStreamFrame *frame,
    uint8_t *output,
    size_t output_capacity,
    size_t *encoded_size)
{
    if (encoded_size != NULL)
    {
        *encoded_size = 0U;
    }
    if ((frame == NULL) || (output == NULL) || (encoded_size == NULL))
    {
        return AUDIO_STREAM_FRAME_INVALID_ARGUMENT;
    }

    size_t payload_size;
    switch (frame->type)
    {
    case AUDIO_STREAM_RECORD_BEGIN:
        if ((frame->sequence != 0U) || (frame->sample_count != 0U))
        {
            return AUDIO_STREAM_FRAME_INVALID_RECORD;
        }
        payload_size = AUDIO_STREAM_BEGIN_PAYLOAD_SIZE;
        break;
    case AUDIO_STREAM_RECORD_BLOCK:
        if ((frame->sequence >= AUDIO_STREAM_BLOCK_COUNT) ||
            (frame->sample_count != AUDIO_STREAM_BLOCK_SAMPLES) ||
            (frame->samples == NULL))
        {
            return AUDIO_STREAM_FRAME_INVALID_RECORD;
        }
        payload_size = AUDIO_STREAM_FRAME_MAX_PAYLOAD;
        break;
    case AUDIO_STREAM_RECORD_COMPLETE:
        if ((frame->sequence != AUDIO_STREAM_BLOCK_COUNT) ||
            (frame->sample_count != AUDIO_STREAM_TOTAL_SAMPLES))
        {
            return AUDIO_STREAM_FRAME_INVALID_RECORD;
        }
        payload_size = 0U;
        break;
    case AUDIO_STREAM_RECORD_ABORT:
        if ((frame->sequence > AUDIO_STREAM_BLOCK_COUNT) ||
            (frame->sample_count > AUDIO_STREAM_TOTAL_SAMPLES) ||
            (frame->abort_reason <= AUDIO_STREAM_ABORT_NONE) ||
            (frame->abort_reason > AUDIO_STREAM_ABORT_TRANSMIT_SEQUENCE))
        {
            return AUDIO_STREAM_FRAME_INVALID_RECORD;
        }
        payload_size = AUDIO_STREAM_ABORT_PAYLOAD_SIZE;
        break;
    default:
        return AUDIO_STREAM_FRAME_INVALID_RECORD;
    }

    const size_t total_size = AUDIO_STREAM_FRAME_HEADER_SIZE + payload_size;
    if (output_capacity < total_size)
    {
        return AUDIO_STREAM_FRAME_BUFFER_TOO_SMALL;
    }

    output[0] = 'A';
    output[1] = 'S';
    output[2] = '2';
    output[3] = 'F';
    output[4] = AUDIO_STREAM_PROTOCOL_VERSION;
    output[5] = (uint8_t)frame->type;
    WriteLe16(&output[6], frame->sequence);
    WriteLe16(&output[8], frame->sample_count);
    WriteLe16(&output[10], (uint16_t)payload_size);
    output[12] = 0U;
    output[13] = 0U;
    output[14] = 0U;
    output[15] = 0U;

    uint8_t *payload = &output[AUDIO_STREAM_FRAME_HEADER_SIZE];
    if (frame->type == AUDIO_STREAM_RECORD_BEGIN)
    {
        WriteLe32(&payload[0], AUDIO_STREAM_TOTAL_SAMPLES);
        WriteLe16(&payload[4], AUDIO_STREAM_BLOCK_SAMPLES);
        WriteLe16(&payload[6], AUDIO_STREAM_BLOCK_COUNT);
        WriteLe32(&payload[8], 16000U);
    }
    else if (frame->type == AUDIO_STREAM_RECORD_BLOCK)
    {
        for (uint16_t index = 0U; index < AUDIO_STREAM_BLOCK_SAMPLES; ++index)
        {
            WriteLe16(&payload[2U * index], (uint16_t)frame->samples[index]);
        }
    }
    else if (frame->type == AUDIO_STREAM_RECORD_ABORT)
    {
        WriteLe16(payload, (uint16_t)frame->abort_reason);
    }

    uint32_t crc = Crc32Update(0xFFFFFFFFUL, output, 12U);
    crc = Crc32Update(crc, payload, payload_size) ^ 0xFFFFFFFFUL;
    WriteLe32(&output[12], crc);
    *encoded_size = total_size;
    return AUDIO_STREAM_FRAME_OK;
}
