/* RT-Spark HW1.1 pins: docs/hardware-facts.md, section 6.
 * Reset/IRQ sequencing adapted from RW007 STM32 example at
 * 94df57f856bc2e8661022a379aa1c3d6a3bc5149, Apache-2.0.
 * Copyright (C) 2018 Real-Thread Information Technology Ltd.
 * Changes: HAL + FreeRTOS, shared mutex, deadlines, no legacy boot strapping.
 * See docs/attribution.md and docs/wifi/rw007-poc.md. */
#include "spi2_bus.h"
#include "semphr.h"
#include "stm32f4xx_hal.h"
#ifndef RW007_SPI_PRESCALER
#define RW007_SPI_PRESCALER SPI_BAUDRATEPRESCALER_64
#endif

static SPI_HandleTypeDef spi;
static SemaphoreHandle_t bus_mutex;
static TaskHandle_t owner;
static volatile uint32_t irq_count;
static volatile uint32_t irq_last_tick;
static unsigned spi_hal_status;
unsigned Spi2Bus_Pg11(void) { return Spi2Bus_ReadyLevel(); }
unsigned Spi2Bus_LastHalStatus(void) { return spi_hal_status; }

static void deselect(void)
{
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);
}
static RwStatus begin(void *context)
{
    (void)context;
    if (xSemaphoreTake(bus_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return RW_BUS_BUSY;
    /* Every future flash client must use this same mutex and restore its
     * configuration under it. Stage 1 has no flash transfer client. */
    deselect();
    if (HAL_SPI_Init(&spi) != HAL_OK) {
        (void)xSemaphoreGive(bus_mutex);
        return RW_IO_ERROR;
    }
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_10, GPIO_PIN_RESET);
    return RW_OK;
}
static void end(void *context)
{
    (void)context;
    deselect();
    (void)xSemaphoreGive(bus_mutex);
}
static RwStatus transfer(void *context, const uint8_t *tx, uint8_t *rx, size_t n)
{
    (void)context;
    HAL_StatusTypeDef status = HAL_SPI_TransmitReceive(&spi, (uint8_t *)tx, rx,
                                                       (uint16_t)n, 50);
    spi_hal_status = (unsigned)status;
    if (status == HAL_TIMEOUT) return RW_TIMEOUT;
    return status == HAL_OK ? RW_OK : RW_IO_ERROR;
}
static void clear_irq(void *context)
{
    (void)context;
    (void)ulTaskNotifyTake(pdTRUE, 0);
}
static RwStatus wait_irq(void *context, uint32_t timeout)
{
    (void)context;
    return ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(timeout)) ? RW_OK : RW_TIMEOUT;
}
static uint32_t trace_tick(void *context) { (void)context; return HAL_GetTick(); }
static uint32_t trace_irq_count(void *context) { (void)context; return irq_count; }
static uint32_t trace_hal_status(void *context) { (void)context; return spi_hal_status; }
static void retry_delay(void *context) { (void)context; vTaskDelay(1U); }
const RwIo *Spi2Bus_Io(void)
{
    static const RwIo io = {
        .context = NULL,
        .begin = begin,
        .end = end,
        .transfer = transfer,
        .clear_irq = clear_irq,
        .wait_irq = wait_irq,
        .tick = trace_tick,
        .irq_count = trace_irq_count,
        .hal_status = trace_hal_status,
        .retry_delay = retry_delay
    };
    return &io;
}
uint32_t Spi2Bus_ClockHz(void)
{
    return HAL_RCC_GetPCLK1Freq() / Rw_SpiDivisorFromBr((uint8_t)((SPI2->CR1 >> 3) & 7U));
}
uint32_t Spi2Bus_IrqCount(void) { return irq_count; }
uint32_t Spi2Bus_IrqLastTick(void) { return irq_last_tick; }
uint32_t Spi2Bus_Pclk1Hz(void) { return HAL_RCC_GetPCLK1Freq(); }
uint32_t Spi2Bus_Cr1(void) { return SPI2->CR1; }
unsigned Spi2Bus_ReadyLevel(void)
{
    return HAL_GPIO_ReadPin(GPIOG, GPIO_PIN_11) == GPIO_PIN_SET;
}
RwStatus Spi2Bus_InitAndReset(TaskHandle_t worker)
{
    GPIO_InitTypeDef gpio = {0};
    owner = worker;
    bus_mutex = xSemaphoreCreateMutex();
    if (!bus_mutex) return RW_IO_ERROR;
    __HAL_RCC_GPIOB_CLK_ENABLE(); __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE(); __HAL_RCC_GPIOG_CLK_ENABLE();
    __HAL_RCC_SPI2_CLK_ENABLE();
    deselect();
    gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Pin = GPIO_PIN_12; HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_10; HAL_GPIO_Init(GPIOF, &gpio);
    HAL_GPIO_WritePin(GPIOG, GPIO_PIN_15, GPIO_PIN_RESET);
    gpio.Pin = GPIO_PIN_15; HAL_GPIO_Init(GPIOG, &gpio);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_13, GPIO_PIN_RESET);
    gpio.Pin = GPIO_PIN_13; HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Mode = GPIO_MODE_INPUT; gpio.Pull = GPIO_PULLDOWN;
    gpio.Pin = GPIO_PIN_11; HAL_GPIO_Init(GPIOG, &gpio);
    if (xSemaphoreTake(bus_mutex, pdMS_TO_TICKS(50)) != pdTRUE) return RW_BUS_BUSY;
    /* Firmware 2.0.x is fixed SPI: upstream 9736fb5 removed boot strapping.
     * No speculative legacy BOOT0/BOOT1 manipulation or firmware update. */
    vTaskDelay(pdMS_TO_TICKS(100));
    HAL_GPIO_WritePin(GPIOG, GPIO_PIN_15, GPIO_PIN_SET);
    uint32_t started = HAL_GetTick();
    while (!Spi2Bus_ReadyLevel()) {
        if ((uint32_t)(HAL_GetTick() - started) >= 3000U) {
            end(NULL);
            return RW_TIMEOUT;
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    vTaskDelay(pdMS_TO_TICKS(200));
    gpio.Mode = GPIO_MODE_AF_PP; gpio.Pull = GPIO_NOPULL;
    gpio.Alternate = GPIO_AF5_SPI2;
    gpio.Pin = GPIO_PIN_13; HAL_GPIO_Init(GPIOB, &gpio);
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3; HAL_GPIO_Init(GPIOC, &gpio);
    spi.Instance = SPI2;
    spi.Init.Mode = SPI_MODE_MASTER;
    spi.Init.Direction = SPI_DIRECTION_2LINES;
    spi.Init.DataSize = SPI_DATASIZE_8BIT;
    spi.Init.CLKPolarity = SPI_POLARITY_LOW;
    spi.Init.CLKPhase = SPI_PHASE_1EDGE;
    spi.Init.NSS = SPI_NSS_SOFT;
    spi.Init.BaudRatePrescaler = RW007_SPI_PRESCALER;
    spi.Init.FirstBit = SPI_FIRSTBIT_MSB;
    spi.Init.TIMode = SPI_TIMODE_DISABLE;
    spi.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    spi.Init.CRCPolynomial = 7;
    RwStatus result = HAL_SPI_Init(&spi) == HAL_OK ? RW_OK : RW_IO_ERROR;
    if (result == RW_OK) {
        gpio.Pin = GPIO_PIN_11; gpio.Mode = GPIO_MODE_IT_FALLING;
        gpio.Pull = GPIO_PULLUP;
        HAL_GPIO_Init(GPIOG, &gpio);
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_11);
        HAL_NVIC_SetPriority(EXTI15_10_IRQn, 6, 0);
        HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
    }
    end(NULL);
    return result;
}
void EXTI15_10_IRQHandler(void)
{
    /* PG12/13 sensor interrupts are unused in this isolated environment. */
    if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_11)) {
        __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_11);
        BaseType_t wake = pdFALSE;
        ++irq_count;
        irq_last_tick = HAL_GetTick();
        if (owner) vTaskNotifyGiveFromISR(owner, &wake);
        portYIELD_FROM_ISR(wake);
    }
}
