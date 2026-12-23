#include "aht21.h"

#include "FreeRTOS.h"
#include "swi2c.h"
#include "task.h"

#define AHT21_ADDRESS_WRITE 0x70U
#define AHT21_ADDRESS_READ  0x71U

static AHT21_Status MapBusStatus(Swi2c_Status status)
{
    switch (status)
    {
    case SWI2C_OK:
        return AHT21_OK;
    case SWI2C_NACK_ADDR:
    case SWI2C_NACK_DATA:
        return AHT21_NACK;
    case SWI2C_TIMEOUT:
        return AHT21_TIMEOUT;
    case SWI2C_BUS_BUSY:
        return AHT21_BUS_ERROR;
    case SWI2C_NOT_INITIALIZED:
    default:
        return AHT21_INVALID_STATE;
    }
}

static AHT21_Status WriteTransaction(const uint8_t *data, uint8_t length)
{
    Swi2c_Status bus = Swi2c_TransactionBegin();
    if (bus != SWI2C_OK)
    {
        return MapBusStatus(bus);
    }

    uint8_t started = 0U;
    bus = Swi2c_Start();
    if (bus == SWI2C_OK)
    {
        started = 1U;
        bus = Swi2c_WriteByte(AHT21_ADDRESS_WRITE, SWI2C_NACK_ADDR);
    }
    for (uint8_t index = 0U; (bus == SWI2C_OK) && (index < length); ++index)
    {
        bus = Swi2c_WriteByte(data[index], SWI2C_NACK_DATA);
    }
    if (started != 0U)
    {
        const Swi2c_Status stop_status = Swi2c_Stop();
        if ((bus == SWI2C_OK) && (stop_status != SWI2C_OK))
        {
            bus = stop_status;
        }
    }
    Swi2c_TransactionEnd();
    return MapBusStatus(bus);
}

static AHT21_Status ReadStatus(uint8_t *status_byte)
{
    Swi2c_Status bus = Swi2c_TransactionBegin();
    if (bus != SWI2C_OK)
    {
        return MapBusStatus(bus);
    }

    uint8_t started = 0U;
    bus = Swi2c_Start();
    if (bus == SWI2C_OK)
    {
        started = 1U;
        bus = Swi2c_WriteByte(AHT21_ADDRESS_READ, SWI2C_NACK_ADDR);
    }
    if (bus == SWI2C_OK)
    {
        bus = Swi2c_ReadByte(status_byte, 0U);
    }
    if (started != 0U)
    {
        const Swi2c_Status stop_status = Swi2c_Stop();
        if ((bus == SWI2C_OK) && (stop_status != SWI2C_OK))
        {
            bus = stop_status;
        }
    }
    Swi2c_TransactionEnd();
    return MapBusStatus(bus);
}

static AHT21_Status ReadFrame(uint8_t frame[7])
{
    Swi2c_Status bus = Swi2c_TransactionBegin();
    if (bus != SWI2C_OK)
    {
        return MapBusStatus(bus);
    }

    uint8_t started = 0U;
    bus = Swi2c_Start();
    if (bus == SWI2C_OK)
    {
        started = 1U;
        bus = Swi2c_WriteByte(AHT21_ADDRESS_READ, SWI2C_NACK_ADDR);
    }
    for (uint8_t index = 0U; (bus == SWI2C_OK) && (index < 7U); ++index)
    {
        bus = Swi2c_ReadByte(&frame[index], (index < 6U) ? 1U : 0U);
    }
    if (started != 0U)
    {
        const Swi2c_Status stop_status = Swi2c_Stop();
        if ((bus == SWI2C_OK) && (stop_status != SWI2C_OK))
        {
            bus = stop_status;
        }
    }
    Swi2c_TransactionEnd();
    return MapBusStatus(bus);
}

void AHT21_DeviceInit(AHT21_Device *device)
{
    if (device != NULL)
    {
        device->startup_wait_done = 0U;
        device->initialized = 0U;
    }
}

AHT21_Status AHT21_Initialize(AHT21_Device *device)
{
    if (device == NULL)
    {
        return AHT21_INVALID_STATE;
    }
    if (device->startup_wait_done == 0U)
    {
        vTaskDelay(pdMS_TO_TICKS(100U));
        device->startup_wait_done = 1U;
    }

    uint8_t status_byte = 0U;
    AHT21_Status status = ReadStatus(&status_byte);
    if (status != AHT21_OK)
    {
        device->initialized = 0U;
        return status;
    }
    if ((status_byte & 0x80U) != 0U)
    {
        device->initialized = 0U;
        return AHT21_BUSY;
    }
    if ((status_byte & 0x18U) != 0x18U)
    {
        static const uint8_t initialize_command[] = {0xBEU, 0x08U, 0x00U};
        status = WriteTransaction(initialize_command,
                                  (uint8_t)sizeof(initialize_command));
        if (status != AHT21_OK)
        {
            device->initialized = 0U;
            return status;
        }
        vTaskDelay(pdMS_TO_TICKS(10U));
    }

    device->initialized = 1U;
    return AHT21_OK;
}

AHT21_Status AHT21_Read(AHT21_Device *device, AHT21_Reading *reading)
{
    if ((device == NULL) || (reading == NULL) || (device->initialized == 0U))
    {
        return AHT21_INVALID_STATE;
    }

    static const uint8_t measure_command[] = {0xACU, 0x33U, 0x00U};
    AHT21_Status status = WriteTransaction(measure_command,
                                          (uint8_t)sizeof(measure_command));
    if (status != AHT21_OK)
    {
        return status;
    }

    vTaskDelay(pdMS_TO_TICKS(80U));

    uint8_t frame[7] = {0};
    status = ReadFrame(frame);
    if (status != AHT21_OK)
    {
        return status;
    }

    const AHT21_FrameStatus frame_status = AHT21_ParseFrame(frame, reading);
    switch (frame_status)
    {
    case AHT21_FRAME_OK:
        return AHT21_OK;
    case AHT21_FRAME_CRC_ERROR:
        return AHT21_CRC_ERROR;
    case AHT21_FRAME_BUSY:
        return AHT21_BUSY;
    case AHT21_FRAME_INVALID_ARGUMENT:
    default:
        return AHT21_INVALID_STATE;
    }
}

const char *AHT21_StatusName(AHT21_Status status)
{
    switch (status)
    {
    case AHT21_OK:
        return "OK";
    case AHT21_CRC_ERROR:
        return "CRC_ERROR";
    case AHT21_BUSY:
        return "BUSY";
    case AHT21_NACK:
        return "NACK";
    case AHT21_TIMEOUT:
        return "TIMEOUT";
    case AHT21_BUS_ERROR:
        return "BUS_ERROR";
    case AHT21_INVALID_STATE:
    default:
        return "INVALID_STATE";
    }
}
