#ifndef AHT21_FRAME_H
#define AHT21_FRAME_H

#include <stddef.h>
#include <stdint.h>

typedef enum
{
    AHT21_FRAME_OK = 0,
    AHT21_FRAME_CRC_ERROR,
    AHT21_FRAME_BUSY,
    AHT21_FRAME_INVALID_ARGUMENT
} AHT21_FrameStatus;

typedef struct
{
    int32_t temperature_x100;
    uint16_t humidity_x100;
    uint8_t calibrated;
} AHT21_Reading;

uint8_t AHT21_Crc8(const uint8_t *data, size_t length);
AHT21_FrameStatus AHT21_ParseFrame(const uint8_t frame[7], AHT21_Reading *reading);
int AHT21_FormatTemperature(int32_t temperature_x100, char *buffer, size_t capacity);

#endif /* AHT21_FRAME_H */
