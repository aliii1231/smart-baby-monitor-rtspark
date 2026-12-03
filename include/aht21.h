#ifndef AHT21_H
#define AHT21_H

#include "aht21_frame.h"

#include <stdint.h>

typedef enum
{
    AHT21_OK = 0,
    AHT21_CRC_ERROR,
    AHT21_BUSY,
    AHT21_NACK,
    AHT21_TIMEOUT,
    AHT21_BUS_ERROR,
    AHT21_INVALID_STATE
} AHT21_Status;

typedef struct
{
    uint8_t startup_wait_done;
    uint8_t initialized;
} AHT21_Device;

void AHT21_DeviceInit(AHT21_Device *device);
AHT21_Status AHT21_Initialize(AHT21_Device *device);
AHT21_Status AHT21_Read(AHT21_Device *device, AHT21_Reading *reading);
const char *AHT21_StatusName(AHT21_Status status);

#endif /* AHT21_H */
