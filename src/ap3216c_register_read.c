#include "ap3216c_register_read.h"

int AP3216C_ReadDataRegisters(AP3216C_ReadRegisterFn read_register,
                              void *context,
                              uint8_t data[AP3216C_DATA_REGISTER_COUNT])
{
    if ((read_register == 0) || (data == 0))
    {
        return -1;
    }

    for (uint8_t index = 0U; index < AP3216C_DATA_REGISTER_COUNT; ++index)
    {
        const uint8_t reg =
            (uint8_t)(AP3216C_DATA_REGISTER_START + index);
        const int status = read_register(context, reg, &data[index]);
        if (status != 0)
        {
            return status;
        }
    }
    return 0;
}
