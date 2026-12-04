#include "es8388.h"

#include <string.h>

#define ES8388_ADDRESS_7BIT          0x10U
#define ES8388_PGA_GAIN_24_DB         0x88U
#define ES8388_ADC_VOLUME_0_DB        0x00U
#define ES8388_ADC_FORMAT_I2S_16      0x0CU
#define ES8388_ADC_MCLK_RATIO_256     0x02U
#define ES8388_ADC_MICBIAS_PDN        0x08U

/* Datasheet section 6.2.7 (printed p. 18) omits bit 4 from the Register 15 /
 * ADC Control 7 definition. Treat it as reserved and compare defined bits. */
#define ES8388_ADC_CONTROL7_READ_MASK 0xEFU
#define ES8388_FULL_READ_MASK         0xFFU

static void SetFirstFailure(ES8388_Failure *failure, uint8_t reg,
                            uint8_t expected, uint8_t actual,
                            I2C2_BusStatus bus_status)
{
    if ((failure != NULL) && (failure->reg == 0xFFU))
    {
        failure->reg = reg;
        failure->expected = expected;
        failure->actual = actual;
        failure->bus_status = bus_status;
    }
}

static ES8388_Status RecordWriteVerify(ES8388_VerificationReport *report,
                                       ES8388_Failure *failure,
                                       uint8_t reg, uint8_t written,
                                       uint8_t compare_mask)
{
    if ((report == NULL) || (report->count >= ES8388_VERIFY_MAX_WRITES))
    {
        return ES8388_STATUS_I2C;
    }

    ES8388_VerificationRow *row = &report->rows[report->count++];
    row->reg = reg;
    row->written = written;
    row->read_back = 0xFFU;
    row->compare_mask = compare_mask;
    row->match = 0U;

    const I2C2_BusStatus write_status = I2C2_Write(
        ES8388_ADDRESS_7BIT, reg, &written, 1U);
    const I2C2_BusStatus read_status = I2C2_Read(
        ES8388_ADDRESS_7BIT, reg, &row->read_back, 1U);
    row->bus_status = (write_status != I2C2_BUS_OK) ? write_status : read_status;

    if (row->bus_status != I2C2_BUS_OK)
    {
        ++report->io_error_count;
        SetFirstFailure(failure, reg, written, row->read_back, row->bus_status);
        return ES8388_STATUS_I2C;
    }

    row->match = (uint8_t)(((written ^ row->read_back) & compare_mask) == 0U);
    if (row->match == 0U)
    {
        ++report->mismatch_count;
        SetFirstFailure(failure, reg, written, row->read_back, I2C2_BUS_OK);
        return ES8388_STATUS_READBACK;
    }
    return ES8388_STATUS_OK;
}

static ES8388_Status MergeStatus(ES8388_Status current,
                                 ES8388_Status next)
{
    if ((current == ES8388_STATUS_I2C) || (next == ES8388_STATUS_I2C))
    {
        return ES8388_STATUS_I2C;
    }
    if ((current == ES8388_STATUS_READBACK) ||
        (next == ES8388_STATUS_READBACK))
    {
        return ES8388_STATUS_READBACK;
    }
    return ES8388_STATUS_OK;
}

static ES8388_Status WriteSharedLRCK(ES8388_VerificationReport *report,
                                     ES8388_Failure *failure)
{
    uint8_t value = 0U;
    const I2C2_BusStatus read_status = I2C2_Read(ES8388_ADDRESS_7BIT,
                                                  0x2BU, &value, 1U);
    if (read_status != I2C2_BUS_OK)
    {
        /* Still issue a best-effort write and readback, and retain the I/O
         * error in the table so the remaining codec initialization proceeds. */
        value = 0U;
    }
    value = (uint8_t)((value & (uint8_t)~0xC0U) | 0x80U);

    const ES8388_Status write_status = RecordWriteVerify(
        report, failure, 0x2BU, value, ES8388_FULL_READ_MASK);
    if (read_status != I2C2_BUS_OK)
    {
        ES8388_VerificationRow *row = &report->rows[report->count - 1U];
        if (row->bus_status == I2C2_BUS_OK)
        {
            row->bus_status = read_status;
            row->match = 0U;
            ++report->io_error_count;
        }
        SetFirstFailure(failure, 0x2BU, value, row->read_back, read_status);
        return ES8388_STATUS_I2C;
    }
    return write_status;
}

ES8388_Status ES8388_Initialize(ES8388_VerificationReport *report,
                                ES8388_Failure *failure)
{
    if (report == NULL)
    {
        return ES8388_STATUS_I2C;
    }
    memset(report, 0, sizeof(*report));
    if (failure != NULL)
    {
        failure->reg = 0xFFU;
        failure->expected = 0U;
        failure->actual = 0U;
        failure->bus_status = I2C2_BUS_OK;
    }

    ES8388_Status overall = ES8388_STATUS_OK;
#define WRITE_AND_VERIFY(reg_, value_, mask_) \
    do \
    { \
        overall = MergeStatus(overall, RecordWriteVerify( \
            report, failure, (reg_), (value_), (mask_))); \
    } while (0)

    /* I2S3 master clocks are already active before this codec sequence. */
    WRITE_AND_VERIFY(0x08U, 0x00U, ES8388_FULL_READ_MASK); /* Slave mode. */
    WRITE_AND_VERIFY(0x02U, 0xF3U, ES8388_FULL_READ_MASK); /* Hold DEM/STM. */
    overall = MergeStatus(overall, WriteSharedLRCK(report, failure));
    WRITE_AND_VERIFY(0x00U, 0x05U, ES8388_FULL_READ_MASK); /* Record mode. */
    WRITE_AND_VERIFY(0x01U, 0x40U, ES8388_FULL_READ_MASK); /* Ref / Ibias. */
    WRITE_AND_VERIFY(0x0CU, ES8388_ADC_FORMAT_I2S_16,
                     ES8388_FULL_READ_MASK);
    WRITE_AND_VERIFY(0x0DU, ES8388_ADC_MCLK_RATIO_256,
                     ES8388_FULL_READ_MASK);
    WRITE_AND_VERIFY(0x10U, ES8388_ADC_VOLUME_0_DB,
                     ES8388_FULL_READ_MASK);
    WRITE_AND_VERIFY(0x11U, ES8388_ADC_VOLUME_0_DB,
                     ES8388_FULL_READ_MASK);
    /* The ES8388 User Guide recording startup flow (section 10.2, p. 26)
     * specifies 0x30 for ADC unmute. Bit 4 is reserved and read-masked. */
    WRITE_AND_VERIFY(0x0FU, 0x30U, ES8388_ADC_CONTROL7_READ_MASK);
    WRITE_AND_VERIFY(0x0AU, 0xF0U, ES8388_FULL_READ_MASK);
    WRITE_AND_VERIFY(0x0BU, 0x02U, ES8388_FULL_READ_MASK);
    WRITE_AND_VERIFY(0x09U, ES8388_PGA_GAIN_24_DB,
                     ES8388_FULL_READ_MASK);
    /* The board biases the mic externally; keep codec MICBIAS powered down. */
    WRITE_AND_VERIFY(0x03U, ES8388_ADC_MICBIAS_PDN,
                     ES8388_FULL_READ_MASK);
    WRITE_AND_VERIFY(0x02U, 0x55U, ES8388_FULL_READ_MASK); /* Release DEM/STM. */

#undef WRITE_AND_VERIFY
    return overall;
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
