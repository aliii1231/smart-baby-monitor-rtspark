#include "aht21_frame.h"

#include <stdio.h>

uint8_t AHT21_Crc8(const uint8_t *data, size_t length)
{
    uint8_t crc = 0xFFU;
    if (data == NULL)
    {
        return 0U;
    }

    for (size_t index = 0U; index < length; ++index)
    {
        crc ^= data[index];
        for (uint8_t bit = 0U; bit < 8U; ++bit)
        {
            crc = ((crc & 0x80U) != 0U)
                      ? (uint8_t)((crc << 1U) ^ 0x31U)
                      : (uint8_t)(crc << 1U);
        }
    }
    return crc;
}

AHT21_FrameStatus AHT21_ParseFrame(const uint8_t frame[7], AHT21_Reading *reading)
{
    if ((frame == NULL) || (reading == NULL))
    {
        return AHT21_FRAME_INVALID_ARGUMENT;
    }
    if (AHT21_Crc8(frame, 6U) != frame[6])
    {
        return AHT21_FRAME_CRC_ERROR;
    }
    if ((frame[0] & 0x80U) != 0U)
    {
        return AHT21_FRAME_BUSY;
    }

    const uint32_t humidity_raw = ((uint32_t)frame[1] << 12U) |
                                  ((uint32_t)frame[2] << 4U) |
                                  ((uint32_t)frame[3] >> 4U);
    const uint32_t temperature_raw = (((uint32_t)frame[3] & 0x0FU) << 16U) |
                                     ((uint32_t)frame[4] << 8U) |
                                     (uint32_t)frame[5];
    uint64_t humidity_x100 = ((uint64_t)humidity_raw * 10000U) >> 20U;
    if (humidity_x100 > 10000U)
    {
        humidity_x100 = 10000U;
    }

    reading->humidity_x100 = (uint16_t)humidity_x100;
    reading->temperature_x100 =
        (int32_t)(((uint64_t)temperature_raw * 20000U) >> 20U) - 5000;
    reading->calibrated = ((frame[0] & 0x18U) == 0x18U) ? 1U : 0U;
    return AHT21_FRAME_OK;
}

int AHT21_FormatTemperature(int32_t temperature_x100, char *buffer, size_t capacity)
{
    if ((buffer == NULL) || (capacity == 0U))
    {
        return -1;
    }

    const int64_t signed_value = temperature_x100;
    const uint64_t magnitude = (signed_value < 0)
                                   ? (uint64_t)(-signed_value)
                                   : (uint64_t)signed_value;
    return snprintf(buffer, capacity, "%s%lu.%02lu",
                    (signed_value < 0) ? "-" : "",
                    (unsigned long)(magnitude / 100U),
                    (unsigned long)(magnitude % 100U));
}
