#include "wav_header.h"

#include <stddef.h>

static void PutU16LE(uint8_t *output, uint16_t value)
{
    output[0] = (uint8_t)value;
    output[1] = (uint8_t)(value >> 8U);
}

static void PutU32LE(uint8_t *output, uint32_t value)
{
    output[0] = (uint8_t)value;
    output[1] = (uint8_t)(value >> 8U);
    output[2] = (uint8_t)(value >> 16U);
    output[3] = (uint8_t)(value >> 24U);
}

uint8_t WavHeader_BuildMonoPcm16k16(uint8_t header[WAV_HEADER_SIZE],
                                   uint32_t pcm_bytes)
{
    if ((header == NULL) || ((pcm_bytes & 1U) != 0U) ||
        (pcm_bytes > UINT32_MAX - 36U))
    {
        return 0U;
    }

    header[0] = 'R'; header[1] = 'I'; header[2] = 'F'; header[3] = 'F';
    PutU32LE(&header[4], 36U + pcm_bytes);
    header[8] = 'W'; header[9] = 'A'; header[10] = 'V'; header[11] = 'E';
    header[12] = 'f'; header[13] = 'm'; header[14] = 't'; header[15] = ' ';
    PutU32LE(&header[16], 16U); /* PCM fmt chunk size. */
    PutU16LE(&header[20], 1U);  /* PCM format. */
    PutU16LE(&header[22], 1U);  /* Mono. */
    PutU32LE(&header[24], 16000U);
    PutU32LE(&header[28], 32000U); /* 16000 samples/s * 2 bytes/sample. */
    PutU16LE(&header[32], 2U);     /* Block align. */
    PutU16LE(&header[34], 16U);
    header[36] = 'd'; header[37] = 'a'; header[38] = 't'; header[39] = 'a';
    PutU32LE(&header[40], pcm_bytes);
    return 1U;
}
