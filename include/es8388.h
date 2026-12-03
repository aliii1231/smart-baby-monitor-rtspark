#ifndef ES8388_H
#define ES8388_H

#include "i2c2_bus.h"

#include <stdint.h>

typedef enum
{
    ES8388_STATUS_OK = 0,
    ES8388_STATUS_I2C,
    ES8388_STATUS_READBACK
} ES8388_Status;

typedef struct
{
    uint8_t reg;
    uint8_t expected;
    uint8_t actual;
    I2C2_BusStatus bus_status;
} ES8388_Failure;

ES8388_Status ES8388_Initialize(ES8388_Failure *failure);
const char *ES8388_StatusName(ES8388_Status status);

#endif
