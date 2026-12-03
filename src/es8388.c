#include "es8388.h"

#define ES8388_ADDRESS_7BIT       0x10U
#define ES8388_PGA_GAIN_24_DB      0x88U
#define ES8388_ADC_VOLUME_0_DB     0x00U
#define ES8388_ADC_FORMAT_I2S_16   0x0CU
#define ES8388_ADC_MCLK_RATIO_256  0x02U
#define ES8388_ADC_MICBIAS_PDN     0x08U

static ES8388_Status WriteVerify(uint8_t reg, uint8_t expected,
                                 ES8388_Failure *failure)
{
    I2C2_BusStatus bus_status = I2C2_Write(ES8388_ADDRESS_7BIT, reg,
                                           &expected, 1U);
    if (bus_status != I2C2_BUS_OK)
    {
        if (failure != NULL)
        {
            failure->reg = reg;
            failure->expected = expected;
            failure->actual = 0xFFU;
            failure->bus_status = bus_status;
        }
        return ES8388_STATUS_I2C;
    }

    uint8_t actual = 0xFFU;
    bus_status = I2C2_Read(ES8388_ADDRESS_7BIT, reg, &actual, 1U);
    if (bus_status != I2C2_BUS_OK)
    {
        if (failure != NULL)
        {
            failure->reg = reg;
            failure->expected = expected;
            failure->actual = actual;
            failure->bus_status = bus_status;
        }
        return ES8388_STATUS_I2C;
    }
    if (actual != expected)
    {
        if (failure != NULL)
        {
            failure->reg = reg;
            failure->expected = expected;
            failure->actual = actual;
            failure->bus_status = I2C2_BUS_OK;
        }
        return ES8388_STATUS_READBACK;
    }
    return ES8388_STATUS_OK;
}

static ES8388_Status ReadReg(uint8_t reg, uint8_t *value,
                             ES8388_Failure *failure)
{
    const I2C2_BusStatus status = I2C2_Read(ES8388_ADDRESS_7BIT, reg,
                                             value, 1U);
    if (status != I2C2_BUS_OK)
    {
        if (failure != NULL)
        {
            failure->reg = reg;
            failure->expected = 0U;
            failure->actual = *value;
            failure->bus_status = status;
        }
        return ES8388_STATUS_I2C;
    }
    return ES8388_STATUS_OK;
}

static ES8388_Status WriteSharedLRCK(ES8388_Failure *failure)
{
    uint8_t value = 0U;
    ES8388_Status status = ReadReg(0x2BU, &value, failure);
    if (status != ES8388_STATUS_OK)
    {
        return status;
    }
    /* SLRCK=1 selects the shared LRCK; LRCK_SEL bit 6 must remain zero. */
    value = (uint8_t)((value & (uint8_t)~0xC0U) | 0x80U);
    return WriteVerify(0x2BU, value, failure);
}

ES8388_Status ES8388_Initialize(ES8388_Failure *failure)
{
    if (failure != NULL)
    {
        failure->reg = 0U;
        failure->expected = 0U;
        failure->actual = 0U;
        failure->bus_status = I2C2_BUS_OK;
    }

    ES8388_Status status;
#define WRITE_VERIFY(reg_, value_)                                  \
    do                                                               \
    {                                                                \
        status = WriteVerify((reg_), (value_), failure);             \
        if (status != ES8388_STATUS_OK)                               \
        {                                                            \
            return status;                                           \
        }                                                            \
    } while (0)

    /* Clocking is already running from STM32 I2S3 in master-TX mode. */
    WRITE_VERIFY(0x08U, 0x00U); /* ES8388 serial port slave mode. */
    WRITE_VERIFY(0x02U, 0xF3U); /* Hold ADC/DAC digital state machines reset. */
    status = WriteSharedLRCK(failure);
    if (status != ES8388_STATUS_OK)
    {
        return status;
    }
    WRITE_VERIFY(0x00U, 0x05U); /* Start codec reference / record mode. */
    WRITE_VERIFY(0x01U, 0x40U); /* Analog reference and bias generator. */
    WRITE_VERIFY(0x0CU, ES8388_ADC_FORMAT_I2S_16);
    WRITE_VERIFY(0x0DU, ES8388_ADC_MCLK_RATIO_256);
    WRITE_VERIFY(0x10U, ES8388_ADC_VOLUME_0_DB);
    WRITE_VERIFY(0x11U, ES8388_ADC_VOLUME_0_DB);
    WRITE_VERIFY(0x0FU, 0x30U); /* ADC digital output unmuted. */
    WRITE_VERIFY(0x0AU, 0xF0U); /* Both ADC selectors use differential input. */
    WRITE_VERIFY(0x0BU, 0x02U); /* Differential pair is LINPUT1-RINPUT1. */
    WRITE_VERIFY(0x09U, ES8388_PGA_GAIN_24_DB);
    /* External +3V3_LDO/R39/R40 bias is used; keep codec MICBIAS powered down. */
    WRITE_VERIFY(0x03U, ES8388_ADC_MICBIAS_PDN);
    WRITE_VERIFY(0x02U, 0x55U); /* Release ADC digital state machine reset. */

#undef WRITE_VERIFY
    return ES8388_STATUS_OK;
}

const char *ES8388_StatusName(ES8388_Status status)
{
    switch (status)
    {
    case ES8388_STATUS_OK: return "OK";
    case ES8388_STATUS_I2C: return "I2C_ERROR";
    case ES8388_STATUS_READBACK: return "READBACK_MISMATCH";
    default: return "FAULT";
    }
}
