#ifndef AP3216C_REGISTER_READ_H
#define AP3216C_REGISTER_READ_H

#include <stdint.h>

enum
{
    AP3216C_DATA_REGISTER_START = 0x0AU,
    AP3216C_DATA_REGISTER_COUNT = 6U
};

typedef int (*AP3216C_ReadRegisterFn)(void *context, uint8_t reg,
                                      uint8_t *value);

int AP3216C_ReadDataRegisters(AP3216C_ReadRegisterFn read_register,
                              void *context,
                              uint8_t data[AP3216C_DATA_REGISTER_COUNT]);

#endif
