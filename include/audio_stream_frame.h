#ifndef AUDIO_STREAM_FRAME_H
#define AUDIO_STREAM_FRAME_H

#include "audio_stream.h"

#include <stddef.h>
#include <stdint.h>

#define AUDIO_STREAM_FRAME_HEADER_SIZE 16U
#define AUDIO_STREAM_FRAME_MAX_PAYLOAD (AUDIO_STREAM_BLOCK_SAMPLES * 2U)
#define AUDIO_STREAM_FRAME_MAX_SIZE \
    (AUDIO_STREAM_FRAME_HEADER_SIZE + AUDIO_STREAM_FRAME_MAX_PAYLOAD)

typedef enum
{
    AUDIO_STREAM_RECORD_BEGIN = 1,
    AUDIO_STREAM_RECORD_BLOCK = 2,
    AUDIO_STREAM_RECORD_COMPLETE = 3,
    AUDIO_STREAM_RECORD_ABORT = 4
} AudioStreamRecordType;

typedef struct
{
    AudioStreamRecordType type;
    uint16_t sequence;
    uint16_t sample_count;
    const int16_t *samples;
    AudioStreamAbortReason abort_reason;
} AudioStreamFrame;

typedef enum
{
    AUDIO_STREAM_FRAME_OK = 0,
    AUDIO_STREAM_FRAME_INVALID_ARGUMENT,
    AUDIO_STREAM_FRAME_INVALID_RECORD,
    AUDIO_STREAM_FRAME_BUFFER_TOO_SMALL
} AudioStreamFrameResult;

uint32_t AudioStreamFrame_Crc32(const uint8_t *data, size_t length);
AudioStreamFrameResult AudioStreamFrame_Encode(
    const AudioStreamFrame *frame,
    uint8_t *output,
    size_t output_capacity,
    size_t *encoded_size);

#endif
