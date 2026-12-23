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
Swi2c_Status Swi2c_TransactionBegin(void);
void Swi2c_TransactionEnd(void);
Swi2c_Status Swi2c_Start(void);
Swi2c_Status Swi2c_Stop(void);
Swi2c_Status Swi2c_WriteByte(uint8_t value, Swi2c_Status nack_status);
Swi2c_Status Swi2c_ReadByte(uint8_t *value, uint8_t send_ack);
const char *Swi2c_StatusName(Swi2c_Status status);

#endif /* SWI2C_H */
