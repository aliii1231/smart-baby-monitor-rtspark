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
static uint8_t transaction_active;

static void DelayHalfPeriod(void)
{
    const uint32_t cycles = cycles_per_us * SWI2C_HALF_PERIOD_US;
    const uint32_t start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles)
    {
        /* DWT remains available while FreeRTOS task scheduling is suspended. */
    }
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

Swi2c_Status Swi2c_TransactionBegin(void)
{
    if ((initialized == 0U) || (transaction_active != 0U))
    {
        return SWI2C_NOT_INITIALIZED;
    }
    vTaskSuspendAll();
    transaction_active = 1U;
    return SWI2C_OK;
}

void Swi2c_TransactionEnd(void)
{
    if (transaction_active != 0U)
    {
        transaction_active = 0U;
        (void)xTaskResumeAll();
    }
}

Swi2c_Status Swi2c_Start(void)
{
    if (transaction_active == 0U)
    {
        return SWI2C_NOT_INITIALIZED;
    }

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

Swi2c_Status Swi2c_Stop(void)
{
    if (transaction_active == 0U)
    {
        return SWI2C_NOT_INITIALIZED;
    }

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

Swi2c_Status Swi2c_WriteByte(uint8_t value, Swi2c_Status nack_status)
{
    if (transaction_active == 0U)
    {
        return SWI2C_NOT_INITIALIZED;
    }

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
        DelayHalfPeriod();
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
    const uint8_t acknowledged = (SdaReadHigh() == 0U) ? 1U : 0U;
    SclLow();
    SdaRelease();
    return (acknowledged != 0U) ? SWI2C_OK : nack_status;
}

Swi2c_Status Swi2c_ReadByte(uint8_t *value, uint8_t send_ack)
{
    if ((transaction_active == 0U) || (value == NULL))
    {
        return SWI2C_NOT_INITIALIZED;
    }

    uint8_t received = 0U;
    SdaRelease();
    for (uint8_t bit = 0U; bit < 8U; ++bit)
    {
        DelayHalfPeriod();
        SclRelease();
        Swi2c_Status status = WaitForSclHigh();
        if (status != SWI2C_OK)
        {
            SclLow();
            return status;
        }
        received = (uint8_t)((received << 1U) | SdaReadHigh());
        DelayHalfPeriod();
        SclLow();
    }

    if (send_ack != 0U)
    {
        SdaLow();
    }
    else
    {
        SdaRelease();
    }
    DelayHalfPeriod();
    SclRelease();
    Swi2c_Status status = WaitForSclHigh();
    if (status != SWI2C_OK)
    {
        SclLow();
        SdaRelease();
        return status;
    }
    DelayHalfPeriod();
    SclLow();
    SdaRelease();
    *value = received;
    return SWI2C_OK;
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
