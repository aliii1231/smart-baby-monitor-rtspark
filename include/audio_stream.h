#ifndef AUDIO_STREAM_H
#define AUDIO_STREAM_H

#include <stddef.h>
#include <stdint.h>

#define AUDIO_STREAM_BLOCK_SAMPLES 160U
#define AUDIO_STREAM_BLOCK_COUNT   200U
#define AUDIO_STREAM_TOTAL_SAMPLES \
    (AUDIO_STREAM_BLOCK_SAMPLES * AUDIO_STREAM_BLOCK_COUNT)

typedef enum
{
    AUDIO_STREAM_STATE_IDLE = 0,
    AUDIO_STREAM_STATE_ACTIVE,
    AUDIO_STREAM_STATE_COMPLETE,
    AUDIO_STREAM_STATE_ABORTED
} AudioStreamState;

typedef enum
{
    AUDIO_STREAM_ABORT_NONE = 0,
    AUDIO_STREAM_ABORT_QUEUE_OVERFLOW,
    AUDIO_STREAM_ABORT_DMA_OVERRUN,
    AUDIO_STREAM_ABORT_INVALID_BLOCK,
    AUDIO_STREAM_ABORT_INVALID_STATE,
    AUDIO_STREAM_ABORT_MISSING_BLOCK,
    AUDIO_STREAM_ABORT_DUPLICATE_BLOCK,
    AUDIO_STREAM_ABORT_BLOCK_TOO_LARGE,
    AUDIO_STREAM_ABORT_BLOCK_SIZE_MISMATCH,
    AUDIO_STREAM_ABORT_TOO_MANY_BLOCKS,
    AUDIO_STREAM_ABORT_INCOMPLETE_CAPTURE,
    AUDIO_STREAM_ABORT_SAMPLE_COUNT_MISMATCH,
    AUDIO_STREAM_ABORT_CANCELLED,
    AUDIO_STREAM_ABORT_SERIAL_ERROR,
    AUDIO_STREAM_ABORT_TRANSMIT_SEQUENCE
} AudioStreamAbortReason;

typedef enum
{
    AUDIO_STREAM_RESULT_OK = 0,
    AUDIO_STREAM_RESULT_INVALID_ARGUMENT,
    AUDIO_STREAM_RESULT_INVALID_STATE,
    AUDIO_STREAM_RESULT_ABORTED,
    AUDIO_STREAM_RESULT_DUPLICATE_BLOCK,
    AUDIO_STREAM_RESULT_OUT_OF_ORDER,
    AUDIO_STREAM_RESULT_BLOCK_TOO_LARGE,
    AUDIO_STREAM_RESULT_BLOCK_SIZE_MISMATCH,
    AUDIO_STREAM_RESULT_TOO_MANY_BLOCKS,
    AUDIO_STREAM_RESULT_INCOMPLETE_CAPTURE,
    AUDIO_STREAM_RESULT_SAMPLE_COUNT_MISMATCH
} AudioStreamResult;

typedef struct
{
    uint32_t samples_received;
    uint16_t next_sequence;
    AudioStreamState state;
    AudioStreamAbortReason abort_reason;
} AudioStream;

AudioStreamResult AudioStream_Init(AudioStream *stream);
AudioStreamResult AudioStream_Begin(AudioStream *stream);
AudioStreamResult AudioStream_AddBlock(AudioStream *stream,
                                       uint16_t sequence,
                                       const int16_t *samples,
                                       size_t sample_count);
AudioStreamResult AudioStream_Complete(AudioStream *stream,
                                       uint32_t reported_sample_count);
AudioStreamResult AudioStream_Abort(AudioStream *stream,
                                    AudioStreamAbortReason reason);

#endif
