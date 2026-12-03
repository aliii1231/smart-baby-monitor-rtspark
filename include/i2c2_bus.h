#ifndef I2C2_BUS_H
#define I2C2_BUS_H

#include "stm32f4xx_hal.h"

#include <stdint.h>

typedef enum
{
    I2C2_BUS_OK = 0,
    I2C2_BUS_BUSY,
    I2C2_BUS_NACK,
    I2C2_BUS_TIMEOUT,
    I2C2_BUS_ERROR
} I2C2_BusStatus;

void I2C2_BusInit(void);
I2C2_BusStatus I2C2_Read(uint8_t address7, uint8_t reg, uint8_t *data,
                         uint16_t length);
I2C2_BusStatus I2C2_Write(uint8_t address7, uint8_t reg,
                          const uint8_t *data, uint16_t length);
const char *I2C2_BusStatusName(I2C2_BusStatus status);

#endif
