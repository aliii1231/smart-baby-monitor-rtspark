#include "i2c2_bus.h"

#include "ap3216c_debug.h"
#include "clock_config.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#define I2C2_TIMEOUT_MS       20U
#define I2C2_MUTEX_TIMEOUT_MS 50U
#define I2C2_RECOVERY_DELAY_US 5U

static I2C_HandleTypeDef i2c2;
static SemaphoreHandle_t i2c2_mutex;
static uint8_t i2c2_initialized;

static void DelayUs(uint32_t us)
{
    const uint32_t start = DWT->CYCCNT;
    const uint32_t cycles = (SystemCoreClock / 1000000U) * us;
    while ((uint32_t)(DWT->CYCCNT - start) < cycles)
    {
    }
}

static void ConfigureI2C2Pins(void)
{
    __HAL_RCC_GPIOF_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_I2C2;
    HAL_GPIO_Init(GPIOF, &gpio);
}

void HAL_I2C_MspInit(I2C_HandleTypeDef *handle)
{
    if ((handle != NULL) && (handle->Instance == I2C2))
    {
        __HAL_RCC_I2C2_CLK_ENABLE();
        ConfigureI2C2Pins();
    }
}

static HAL_StatusTypeDef InitPeripheral(void)
{
    i2c2.Instance = I2C2;
    i2c2.Init.ClockSpeed = 100000U;
    i2c2.Init.DutyCycle = I2C_DUTYCYCLE_2;
    i2c2.Init.OwnAddress1 = 0U;
    i2c2.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    i2c2.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    i2c2.Init.OwnAddress2 = 0U;
    i2c2.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    i2c2.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    return HAL_I2C_Init(&i2c2);
}

static uint8_t WaitSCLHigh(void)
{
    const TickType_t start = xTaskGetTickCount();
    while (HAL_GPIO_ReadPin(GPIOF, GPIO_PIN_1) == GPIO_PIN_RESET)
    {
        if ((xTaskGetTickCount() - start) >= pdMS_TO_TICKS(2U))
        {
            return 0U;
        }
    }
    return 1U;
}

static void RecoverBus(void)
{
    HAL_I2C_DeInit(&i2c2);
    __HAL_RCC_GPIOF_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    gpio.Mode = GPIO_MODE_OUTPUT_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    HAL_GPIO_Init(GPIOF, &gpio);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0 | GPIO_PIN_1, GPIO_PIN_SET);

    for (uint8_t pulse = 0U; (pulse < 9U) &&
         (HAL_GPIO_ReadPin(GPIOF, GPIO_PIN_0) == GPIO_PIN_RESET); ++pulse)
    {
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_RESET);
        DelayUs(I2C2_RECOVERY_DELAY_US);
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_SET);
        (void)WaitSCLHigh();
        DelayUs(I2C2_RECOVERY_DELAY_US);
    }

    /* STOP: drive SDA low while SCL is low, then release SCL and SDA. */
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0, GPIO_PIN_RESET);
    DelayUs(I2C2_RECOVERY_DELAY_US);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_1, GPIO_PIN_SET);
    (void)WaitSCLHigh();
    DelayUs(I2C2_RECOVERY_DELAY_US);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_0, GPIO_PIN_SET);
    DelayUs(I2C2_RECOVERY_DELAY_US);

    __HAL_RCC_I2C2_FORCE_RESET();
    __HAL_RCC_I2C2_RELEASE_RESET();
    (void)InitPeripheral(); /* HAL MSP restores PF0/PF1 AF4 before unlock. */
}

static I2C2_BusStatus MapHAL(HAL_StatusTypeDef status)
{
    if (status == HAL_OK)
    {
        return I2C2_BUS_OK;
    }
    if (status == HAL_TIMEOUT)
    {
        return I2C2_BUS_TIMEOUT;
    }
    if ((i2c2.ErrorCode & HAL_I2C_ERROR_AF) != 0U)
    {
        return I2C2_BUS_NACK;
    }
    if ((i2c2.ErrorCode & HAL_I2C_ERROR_TIMEOUT) != 0U)
    {
        return I2C2_BUS_TIMEOUT;
    }
    return I2C2_BUS_ERROR;
}

void I2C2_BusInit(void)
{
    if (i2c2_initialized != 0U)
    {
        return;
    }
    if (i2c2_mutex == NULL)
    {
        i2c2_mutex = xSemaphoreCreateMutex();
    }
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_I2C2_CLK_ENABLE();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    if ((i2c2_mutex == NULL) || (InitPeripheral() != HAL_OK))
    {
        Error_Handler();
    }
    i2c2_initialized = 1U;
}

static I2C2_BusStatus Transfer(uint8_t address7, uint8_t reg,
                              uint8_t *read_data, const uint8_t *write_data,
                              uint16_t length)
{
    if ((i2c2_mutex == NULL) ||
        (xSemaphoreTake(i2c2_mutex,
                        pdMS_TO_TICKS(I2C2_MUTEX_TIMEOUT_MS)) != pdPASS))
    {
        return I2C2_BUS_BUSY;
    }

    HAL_StatusTypeDef hal_status;
    if (read_data != NULL)
    {
        hal_status = HAL_I2C_Mem_Read(&i2c2, (uint16_t)address7 << 1U, reg,
                                      I2C_MEMADD_SIZE_8BIT, read_data, length,
                                      I2C2_TIMEOUT_MS);
    }
    else
    {
        hal_status = HAL_I2C_Mem_Write(&i2c2, (uint16_t)address7 << 1U, reg,
                                       I2C_MEMADD_SIZE_8BIT,
                                       (uint8_t *)write_data, length,
                                       I2C2_TIMEOUT_MS);
    }
    I2C2_BusStatus result = MapHAL(hal_status);
    if (hal_status != HAL_OK)
    {
        RecoverBus();
    }
    (void)xSemaphoreGive(i2c2_mutex);
    return result;
}

I2C2_BusStatus I2C2_Read(uint8_t address7, uint8_t reg, uint8_t *data,
                         uint16_t length)
{
    if ((data == NULL) || (length == 0U))
    {
        return I2C2_BUS_ERROR;
    }
    return Transfer(address7, reg, data, NULL, length);
}

#if (AP3216C_DEBUG_MODE == AP3216C_DEBUG_COMPARE) || \
    (AP3216C_DEBUG_MODE == AP3216C_DEBUG_FULL)
I2C2_BusStatus I2C2_ReadStopStart(uint8_t address7, uint8_t reg,
                                  uint8_t *data, uint16_t length)
{
    if ((data == NULL) || (length == 0U))
    {
        return I2C2_BUS_ERROR;
    }
    if ((i2c2_mutex == NULL) ||
        (xSemaphoreTake(i2c2_mutex,
                        pdMS_TO_TICKS(I2C2_MUTEX_TIMEOUT_MS)) != pdPASS))
    {
        return I2C2_BUS_BUSY;
    }

    const uint16_t address = (uint16_t)address7 << 1U;
    HAL_StatusTypeDef hal_status = HAL_I2C_Master_Transmit(
        &i2c2, address, &reg, 1U, I2C2_TIMEOUT_MS); /* HAL ends this with STOP. */
    if (hal_status == HAL_OK)
    {
        hal_status = HAL_I2C_Master_Receive(&i2c2, address, data, length,
                                           I2C2_TIMEOUT_MS);
    }
    const I2C2_BusStatus result = MapHAL(hal_status);
    if (hal_status != HAL_OK)
    {
        RecoverBus();
    }
    (void)xSemaphoreGive(i2c2_mutex);
    return result;
}
#endif

I2C2_BusStatus I2C2_Write(uint8_t address7, uint8_t reg,
                          const uint8_t *data, uint16_t length)
{
    if ((data == NULL) || (length == 0U))
    {
        return I2C2_BUS_ERROR;
    }
    return Transfer(address7, reg, NULL, data, length);
}

const char *I2C2_BusStatusName(I2C2_BusStatus status)
{
    switch (status)
    {
    case I2C2_BUS_OK: return "OK";
    case I2C2_BUS_BUSY: return "BUS_BUSY";
    case I2C2_BUS_NACK: return "NACK";
    case I2C2_BUS_TIMEOUT: return "TIMEOUT";
    case I2C2_BUS_ERROR: default: return "BUS_ERROR";
    }
}
