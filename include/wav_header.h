#ifndef WAV_HEADER_H
#define WAV_HEADER_H

#include <stdint.h>

#define WAV_HEADER_SIZE 44U

uint8_t WavHeader_BuildMonoPcm16k16(uint8_t header[WAV_HEADER_SIZE],
                                   uint32_t pcm_bytes);

#endif
