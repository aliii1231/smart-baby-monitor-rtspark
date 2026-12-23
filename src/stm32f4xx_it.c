#include "stm32f4xx_hal.h"

static TIM_HandleTypeDef htim6;

HAL_StatusTypeDef HAL_InitTick(uint32_t tick_priority)
{
    uint32_t timer_clock = HAL_RCC_GetPCLK1Freq();

    __HAL_RCC_TIM6_CLK_ENABLE();
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_HCLK_DIV1)
    {
        timer_clock *= 2U;
    }

    htim6.Instance = TIM6;
    htim6.Init.Prescaler = (timer_clock / 1000000U) - 1U;
    htim6.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim6.Init.Period = 999U;
    htim6.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim6.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(&htim6) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Priority 6 is below the FreeRTOS syscall ceiling (priority 5), and this
     * HAL-only tick handler never calls FreeRTOS APIs. */
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn, TICK_INT_PRIORITY, 0U);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
    if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK)
    {
        return HAL_ERROR;
    }

    (void)tick_priority;
    uwTickPrio = TICK_INT_PRIORITY;
    return HAL_OK;
}

void HAL_SuspendTick(void)
{
    __HAL_TIM_DISABLE_IT(&htim6, TIM_IT_UPDATE);
}

void HAL_ResumeTick(void)
{
    __HAL_TIM_ENABLE_IT(&htim6, TIM_IT_UPDATE);
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
    if (htim->Instance == TIM6)
    {
        HAL_IncTick();
    }
}

void TIM6_DAC_IRQHandler(void)
{
    HAL_TIM_IRQHandler(&htim6);
}
