#include "app_tasks.h"
#include "clock_config.h"
#include "stm32f4xx_hal.h"
#include "usart1_log.h"

#include <stdio.h>

static void AppendResetFlag(char *buffer, size_t capacity, size_t *used,
                            const char *name, uint32_t reset_flags,
                            uint32_t flag)
{
    const uint32_t flag_mask = 1UL << (flag & RCC_FLAG_MASK);
    if ((reset_flags & flag_mask) != 0U && *used < capacity)
    {
        const int written = snprintf(&buffer[*used], capacity - *used,
                                     "%s%s", (*used == 0U) ? "" : ", ", name);
        if (written > 0)
        {
            *used += (size_t)written;
        }
    }
}

int main(void)
{
    HAL_NVIC_SetPriorityGrouping(NVIC_PRIORITYGROUP_4);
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
    char decoded_flags[96] = {0};
    size_t flags_length = 0U;
    AppendResetFlag(decoded_flags, sizeof(decoded_flags), &flags_length,
                    "POR", reset_flags, RCC_FLAG_PORRST);
    AppendResetFlag(decoded_flags, sizeof(decoded_flags), &flags_length,
                    "PIN", reset_flags, RCC_FLAG_PINRST);
    AppendResetFlag(decoded_flags, sizeof(decoded_flags), &flags_length,
                    "SFT", reset_flags, RCC_FLAG_SFTRST);
    AppendResetFlag(decoded_flags, sizeof(decoded_flags), &flags_length,
                    "IWDG", reset_flags, RCC_FLAG_IWDGRST);
    AppendResetFlag(decoded_flags, sizeof(decoded_flags), &flags_length,
                    "WWDG", reset_flags, RCC_FLAG_WWDGRST);
    AppendResetFlag(decoded_flags, sizeof(decoded_flags), &flags_length,
                    "BOR", reset_flags, RCC_FLAG_BORRST);
    AppendResetFlag(decoded_flags, sizeof(decoded_flags), &flags_length,
                    "LPWR", reset_flags, RCC_FLAG_LPWRRST);

    USART1_Log("RT-Spark Stage 2 boot | SYSCLK=%lu Hz | HAL=0x%08lX",
               (unsigned long)SystemCoreClock,
               (unsigned long)HAL_GetHalVersion());
    USART1_Log("Reset cause flags: %s",
               (flags_length == 0U) ? "none" : decoded_flags);
    __HAL_RCC_CLEAR_RESET_FLAGS();

    AppTasks_SetResetCause((flags_length == 0U) ? "none" : decoded_flags);
    AppTasks_Start();
    for (;;)
    {
        /* The scheduler should not return. */
    }
}
