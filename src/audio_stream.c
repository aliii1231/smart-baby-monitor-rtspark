#include "audio_stream.h"

static AudioStreamResult AbortWith(AudioStream *stream,
                                   AudioStreamAbortReason reason,
                                   AudioStreamResult result)
{
    stream->state = AUDIO_STREAM_STATE_ABORTED;
    stream->abort_reason = reason;
    return result;
}

AudioStreamResult AudioStream_Init(AudioStream *stream)
{
    if (stream == NULL)
    {
        return AUDIO_STREAM_RESULT_INVALID_ARGUMENT;
    }

    stream->samples_received = 0U;
    stream->next_sequence = 0U;
    stream->state = AUDIO_STREAM_STATE_IDLE;
    stream->abort_reason = AUDIO_STREAM_ABORT_NONE;
    return AUDIO_STREAM_RESULT_OK;
}

AudioStreamResult AudioStream_Begin(AudioStream *stream)
{
    if (stream == NULL)
    {
        return AUDIO_STREAM_RESULT_INVALID_ARGUMENT;
    }
    if (stream->state != AUDIO_STREAM_STATE_IDLE)
    {
        if (stream->state == AUDIO_STREAM_STATE_ACTIVE)
        {
            return AbortWith(stream, AUDIO_STREAM_ABORT_INVALID_STATE,
                             AUDIO_STREAM_RESULT_INVALID_STATE);
        }
        return (stream->state == AUDIO_STREAM_STATE_ABORTED) ?
               AUDIO_STREAM_RESULT_ABORTED :
               AUDIO_STREAM_RESULT_INVALID_STATE;
    }

    stream->samples_received = 0U;
    stream->next_sequence = 0U;
    stream->abort_reason = AUDIO_STREAM_ABORT_NONE;
    stream->state = AUDIO_STREAM_STATE_ACTIVE;
    return AUDIO_STREAM_RESULT_OK;
}

AudioStreamResult AudioStream_AddBlock(AudioStream *stream,
                                       uint16_t sequence,
                                       const int16_t *samples,
                                       size_t sample_count)
{
    if (stream == NULL)
    {
        return AUDIO_STREAM_RESULT_INVALID_ARGUMENT;
    }
    if (stream->state != AUDIO_STREAM_STATE_ACTIVE)
    {
        return (stream->state == AUDIO_STREAM_STATE_ABORTED) ?
               AUDIO_STREAM_RESULT_ABORTED :
               AUDIO_STREAM_RESULT_INVALID_STATE;
    }
    if (samples == NULL)
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_INVALID_BLOCK,
                         AUDIO_STREAM_RESULT_INVALID_ARGUMENT);
    }
    if (sample_count > AUDIO_STREAM_BLOCK_SAMPLES)
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_BLOCK_TOO_LARGE,
                         AUDIO_STREAM_RESULT_BLOCK_TOO_LARGE);
    }
    if (sample_count != AUDIO_STREAM_BLOCK_SAMPLES)
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_BLOCK_SIZE_MISMATCH,
                         AUDIO_STREAM_RESULT_BLOCK_SIZE_MISMATCH);
    }
    if (stream->next_sequence >= AUDIO_STREAM_BLOCK_COUNT)
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_TOO_MANY_BLOCKS,
                         AUDIO_STREAM_RESULT_TOO_MANY_BLOCKS);
    }
    if (sequence < stream->next_sequence)
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_DUPLICATE_BLOCK,
                         AUDIO_STREAM_RESULT_DUPLICATE_BLOCK);
    }
    if (sequence > stream->next_sequence)
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_MISSING_BLOCK,
                         AUDIO_STREAM_RESULT_OUT_OF_ORDER);
    }

    ++stream->next_sequence;
    stream->samples_received += (uint32_t)sample_count;
    return AUDIO_STREAM_RESULT_OK;
}

AudioStreamResult AudioStream_Complete(AudioStream *stream,
                                       uint32_t reported_sample_count)
{
    if (stream == NULL)
    {
        return AUDIO_STREAM_RESULT_INVALID_ARGUMENT;
    }
    if (stream->state == AUDIO_STREAM_STATE_ABORTED)
    {
        return AUDIO_STREAM_RESULT_ABORTED;
    }
    if (stream->state != AUDIO_STREAM_STATE_ACTIVE)
    {
        return AUDIO_STREAM_RESULT_INVALID_STATE;
    }
    if (stream->next_sequence != AUDIO_STREAM_BLOCK_COUNT)
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_INCOMPLETE_CAPTURE,
                         AUDIO_STREAM_RESULT_INCOMPLETE_CAPTURE);
    }
    if ((stream->samples_received != AUDIO_STREAM_TOTAL_SAMPLES) ||
        (reported_sample_count != AUDIO_STREAM_TOTAL_SAMPLES) ||
        (reported_sample_count != stream->samples_received))
    {
        return AbortWith(stream, AUDIO_STREAM_ABORT_SAMPLE_COUNT_MISMATCH,
                         AUDIO_STREAM_RESULT_SAMPLE_COUNT_MISMATCH);
    }

    stream->state = AUDIO_STREAM_STATE_COMPLETE;
    return AUDIO_STREAM_RESULT_OK;
}

AudioStreamResult AudioStream_Abort(AudioStream *stream,
                                    AudioStreamAbortReason reason)
{
    if (stream == NULL)
    {
        return AUDIO_STREAM_RESULT_INVALID_ARGUMENT;
    }
    if ((stream->state == AUDIO_STREAM_STATE_COMPLETE) ||
        (stream->state == AUDIO_STREAM_STATE_ABORTED))
    {
        return AUDIO_STREAM_RESULT_INVALID_STATE;
    }
    if ((reason <= AUDIO_STREAM_ABORT_NONE) ||
        (reason > AUDIO_STREAM_ABORT_TRANSMIT_SEQUENCE))
    {
        return AUDIO_STREAM_RESULT_INVALID_ARGUMENT;
    }

    stream->state = AUDIO_STREAM_STATE_ABORTED;
    stream->abort_reason = reason;
    return AUDIO_STREAM_RESULT_OK;
}
