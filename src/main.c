#include "clock_config.h"
#include "stm32f4xx_hal.h"
#include "usart1_log.h"

int main(void)
{
    HAL_Init();
    SystemClock_Config();

    __HAL_RCC_GPIOF_CLK_ENABLE();
    GPIO_InitTypeDef led = {0};
    led.Pin = GPIO_PIN_12;
    led.Mode = GPIO_MODE_OUTPUT_PP;
    led.Pull = GPIO_NOPULL;
    led.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOF, &led);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_12, GPIO_PIN_SET);

    USART1_Log_Init();

    const uint32_t reset_flags = RCC->CSR;
    USART1_Log("RT-Spark Stage 1 boot | SYSCLK=%lu Hz | HAL=0x%08lX",
               (unsigned long)SystemCoreClock,
               (unsigned long)HAL_GetHalVersion());
    USART1_Log("Reset cause flags: RCC_CSR=0x%08lX", (unsigned long)reset_flags);

    uint32_t uptime_seconds = 0U;
    for (;;)
    {
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_12, GPIO_PIN_RESET);
        HAL_Delay(500U);
        HAL_GPIO_WritePin(GPIOF, GPIO_PIN_12, GPIO_PIN_SET);
        HAL_Delay(500U);
        uptime_seconds++;
        USART1_Log("uptime=%lu s", (unsigned long)uptime_seconds);
    }
}
