#ifndef SWI2C_H
#define SWI2C_H

#include <stdint.h>

typedef enum
{
    SWI2C_OK = 0,
    SWI2C_BUS_BUSY,
    SWI2C_NACK_ADDR,
    SWI2C_NACK_DATA,
    SWI2C_TIMEOUT,
    SWI2C_NOT_INITIALIZED
} Swi2c_Status;

void Swi2c_Init(void);
Swi2c_Status Swi2c_ProbeAddress(uint8_t address_7bit,
                                uint8_t *idle_scl_high,
                                uint8_t *idle_sda_high,
                                uint32_t *half_period_us,
                                uint32_t *transaction_us);
const char *Swi2c_StatusName(Swi2c_Status status);

#endif /* SWI2C_H */
