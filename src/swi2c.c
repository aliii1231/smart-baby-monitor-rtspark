#include "swi2c.h"

#include "FreeRTOS.h"
#include "stm32f4xx_hal.h"
#include "task.h"

#define SWI2C_HALF_PERIOD_US 5U
#define SWI2C_STRETCH_TIMEOUT_US 1000U

#define SWI2C_SCL_PIN GPIO_PIN_0
#define SWI2C_SDA_PIN GPIO_PIN_1

static uint32_t cycles_per_us;
static uint8_t initialized;

static void DelayCycles(uint32_t cycles)
{
    const uint32_t start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles)
    {
        /* DWT cycle counter keeps running while FreeRTOS tasks are suspended. */
    }
}

static void DelayHalfPeriod(void)
{
    DelayCycles(cycles_per_us * SWI2C_HALF_PERIOD_US);
}

static uint32_t CyclesToUs(uint32_t cycles)
{
    return (cycles + (cycles_per_us / 2U)) / cycles_per_us;
}

static void SclRelease(void)
{
    HAL_GPIO_WritePin(GPIOE, SWI2C_SCL_PIN, GPIO_PIN_SET);
}

static void SclLow(void)
{
    HAL_GPIO_WritePin(GPIOE, SWI2C_SCL_PIN, GPIO_PIN_RESET);
}

static void SdaRelease(void)
{
    HAL_GPIO_WritePin(GPIOE, SWI2C_SDA_PIN, GPIO_PIN_SET);
}

static void SdaLow(void)
{
    HAL_GPIO_WritePin(GPIOE, SWI2C_SDA_PIN, GPIO_PIN_RESET);
}

static uint8_t SclReadHigh(void)
{
    return (HAL_GPIO_ReadPin(GPIOE, SWI2C_SCL_PIN) == GPIO_PIN_SET) ? 1U : 0U;
}

static uint8_t SdaReadHigh(void)
{
    return (HAL_GPIO_ReadPin(GPIOE, SWI2C_SDA_PIN) == GPIO_PIN_SET) ? 1U : 0U;
}

static Swi2c_Status WaitForSclHigh(void)
{
    const uint32_t start = DWT->CYCCNT;
    const uint32_t timeout_cycles = cycles_per_us * SWI2C_STRETCH_TIMEOUT_US;
    while (SclReadHigh() == 0U)
    {
        if ((uint32_t)(DWT->CYCCNT - start) >= timeout_cycles)
        {
            return SWI2C_TIMEOUT;
        }
    }
    return SWI2C_OK;
}

static Swi2c_Status StartCondition(void)
{
    SdaRelease();
    SclRelease();

    Swi2c_Status status = WaitForSclHigh();
    if (status != SWI2C_OK)
    {
        return status;
    }
    DelayHalfPeriod();
    if (SdaReadHigh() == 0U)
    {
        return SWI2C_BUS_BUSY;
    }

    SdaLow();
    DelayHalfPeriod();
    SclLow();
    return SWI2C_OK;
}

static Swi2c_Status StopCondition(void)
{
    SdaLow();
    DelayHalfPeriod();
    SclRelease();

    Swi2c_Status status = WaitForSclHigh();
    if (status != SWI2C_OK)
    {
        SdaRelease();
        return status;
    }
    DelayHalfPeriod();
    SdaRelease();
    DelayHalfPeriod();
    return SWI2C_OK;
}

static Swi2c_Status WriteByte(uint8_t value, uint8_t *acknowledged,
                              uint32_t *measured_half_period_us)
{
    for (uint8_t bit = 0U; bit < 8U; ++bit)
    {
        if ((value & 0x80U) != 0U)
        {
            SdaRelease();
        }
        else
        {
            SdaLow();
        }

        DelayHalfPeriod();
        SclRelease();
        Swi2c_Status status = WaitForSclHigh();
        if (status != SWI2C_OK)
        {
            SclLow();
            return status;
        }
        if (bit == 0U)
        {
            const uint32_t high_start = DWT->CYCCNT;
            DelayHalfPeriod();
            *measured_half_period_us =
                CyclesToUs(DWT->CYCCNT - high_start);
        }
        else
        {
            DelayHalfPeriod();
        }
        SclLow();
        value <<= 1U;
    }

    SdaRelease();
    DelayHalfPeriod();
    SclRelease();
    Swi2c_Status status = WaitForSclHigh();
    if (status != SWI2C_OK)
    {
        SclLow();
        return status;
    }
    DelayHalfPeriod();
    const uint8_t ack = (SdaReadHigh() == 0U) ? 1U : 0U;
    SclLow();
    *acknowledged = ack;
    return SWI2C_OK;
}

void Swi2c_Init(void)
{
    __HAL_RCC_GPIOE_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOE, SWI2C_SCL_PIN | SWI2C_SDA_PIN, GPIO_PIN_SET);

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = SWI2C_SCL_PIN | SWI2C_SDA_PIN;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOE, &gpio);

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    cycles_per_us = SystemCoreClock / 1000000U;
    initialized = (cycles_per_us != 0U) ? 1U : 0U;
}

Swi2c_Status Swi2c_ProbeAddress(uint8_t address_7bit,
                                uint8_t *idle_scl_high,
                                uint8_t *idle_sda_high,
                                uint32_t *half_period_us,
                                uint32_t *transaction_us)
{
    if ((initialized == 0U) || (address_7bit > 0x7FU) ||
        (idle_scl_high == NULL) || (idle_sda_high == NULL) ||
        (half_period_us == NULL) || (transaction_us == NULL))
    {
        return SWI2C_NOT_INITIALIZED;
    }

    vTaskSuspendAll();
    const uint32_t transaction_start = DWT->CYCCNT;
    *half_period_us = 0U;
    *transaction_us = 0U;

    Swi2c_Status status = StartCondition();
    if (status == SWI2C_OK)
    {
        uint8_t ack = 0U;
        status = WriteByte((uint8_t)(address_7bit << 1U), &ack,
                           half_period_us);
        if ((status == SWI2C_OK) && (ack == 0U))
        {
            status = SWI2C_NACK_ADDR;
        }

        const Swi2c_Status stop_status = StopCondition();
        if ((status == SWI2C_OK) && (stop_status != SWI2C_OK))
        {
            status = stop_status;
        }
        if (*half_period_us == 0U)
        {
            *half_period_us = SWI2C_HALF_PERIOD_US;
        }
    }

    *transaction_us = CyclesToUs(DWT->CYCCNT - transaction_start);
    *idle_scl_high = SclReadHigh();
    *idle_sda_high = SdaReadHigh();
    if ((status == SWI2C_OK) &&
        ((*idle_scl_high == 0U) || (*idle_sda_high == 0U)))
    {
        status = SWI2C_BUS_BUSY;
    }

    (void)xTaskResumeAll();
    return status;
}

const char *Swi2c_StatusName(Swi2c_Status status)
{
    switch (status)
    {
    case SWI2C_OK:
        return "ACK";
    case SWI2C_BUS_BUSY:
        return "BUS_BUSY";
    case SWI2C_NACK_ADDR:
        return "NACK_ADDR";
    case SWI2C_NACK_DATA:
        return "NACK_DATA";
    case SWI2C_TIMEOUT:
        return "TIMEOUT";
    case SWI2C_NOT_INITIALIZED:
    default:
        return "NOT_INITIALIZED";
    }
}
