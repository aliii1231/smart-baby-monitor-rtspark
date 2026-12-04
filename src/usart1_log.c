#include "usart1_log.h"
#include "clock_config.h"
#include "stm32f4xx_hal.h"
#include "task.h"

#include <stdarg.h>
#include <stdio.h>

#ifndef USART1_BAUD_RATE
#define USART1_BAUD_RATE 115200U
#endif

static UART_HandleTypeDef huart1;
static SemaphoreHandle_t log_mutex;

void USART1_Log_SetMutex(SemaphoreHandle_t mutex)
{
    log_mutex = mutex;
}

void USART1_Log_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART1_CLK_ENABLE();

    gpio.Pin = GPIO_PIN_9 | GPIO_PIN_10;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &gpio);

    huart1.Instance = USART1;
    huart1.Init.BaudRate = USART1_BAUD_RATE;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart1) != HAL_OK)
    {
        Error_Handler();
    }
}

void USART1_Log(const char *format, ...)
{
    char buffer[192];
    va_list arguments;
    va_start(arguments, format);
    int length = vsnprintf(buffer, sizeof(buffer) - 2U, format, arguments);
    va_end(arguments);

    if (length < 0)
    {
        return;
    }
    if ((size_t)length > sizeof(buffer) - 3U)
    {
        length = (int)(sizeof(buffer) - 3U);
    }

    buffer[length++] = '\r';
    buffer[length++] = '\n';

    BaseType_t mutex_taken = pdFALSE;
    if ((log_mutex != NULL) &&
        (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING))
    {
        if (xSemaphoreTake(log_mutex, portMAX_DELAY) != pdTRUE)
        {
            return;
        }
        mutex_taken = pdTRUE;
    }

    (void)HAL_UART_Transmit(&huart1, (uint8_t *)buffer, (uint16_t)length, HAL_MAX_DELAY);
    if (mutex_taken == pdTRUE)
    {
        (void)xSemaphoreGive(log_mutex);
    }
}

#if defined(AUDIO_WAV_DUMP) && AUDIO_WAV_DUMP
uint8_t USART1_SendWavPcm16Mono(const int16_t *samples,
                               uint32_t sample_count)
{
    static const uint8_t end_marker[] = "WAVEND\r\n";
    char begin_marker[32];
    if ((samples == NULL) || (sample_count != 16000U) || (log_mutex == NULL))
    {
        return 0U;
    }

    const int marker_len = snprintf(begin_marker, sizeof(begin_marker),
                                    "WAVBEGIN %lu\r\n",
                                    (unsigned long)(sample_count * 2U));
    if ((marker_len <= 0) || ((size_t)marker_len >= sizeof(begin_marker)))
    {
        return 0U;
    }
    if (xSemaphoreTake(log_mutex, portMAX_DELAY) != pdTRUE)
    {
        return 0U;
    }

    uint8_t success = 1U;
    if (HAL_UART_Transmit(&huart1, (uint8_t *)begin_marker,
                          (uint16_t)marker_len, HAL_MAX_DELAY) != HAL_OK)
    {
        success = 0U;
    }
    if ((success != 0U) &&
        (HAL_UART_Transmit(&huart1, (uint8_t *)(void *)samples,
                           (uint16_t)(sample_count * 2U),
                           HAL_MAX_DELAY) != HAL_OK))
    {
        success = 0U;
    }
    if ((success != 0U) &&
        (HAL_UART_Transmit(&huart1, (uint8_t *)end_marker,
                           (uint16_t)(sizeof(end_marker) - 1U),
                           HAL_MAX_DELAY) != HAL_OK))
    {
        success = 0U;
    }
    (void)xSemaphoreGive(log_mutex);
    return success;
}
#endif
