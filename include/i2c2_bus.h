#ifndef I2C2_BUS_H
#define I2C2_BUS_H

#include "ap3216c_debug.h"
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
#if (AP3216C_DEBUG_MODE == AP3216C_DEBUG_COMPARE) || \
    (AP3216C_DEBUG_MODE == AP3216C_DEBUG_FULL)
/* Diagnostic read with STOP after the register-address write, then a new START. */
I2C2_BusStatus I2C2_ReadStopStart(uint8_t address7, uint8_t reg,
                                  uint8_t *data, uint16_t length);
#endif
I2C2_BusStatus I2C2_Write(uint8_t address7, uint8_t reg,
                          const uint8_t *data, uint16_t length);
const char *I2C2_BusStatusName(I2C2_BusStatus status);

#endif
