#include "audio_capture.h"

#include "stm32f4xx_hal_i2s_ex.h"
#include "clock_config.h"

#include <stddef.h>

static I2S_HandleTypeDef hi2s3;
static DMA_HandleTypeDef hdma_i2s3_tx;
static DMA_HandleTypeDef hdma_i2s3ext_rx;
static TaskHandle_t audio_task_handle;
static uint16_t tx_zero_ring[AUDIO_DMA_WORDS_TOTAL];
static int16_t rx_ring[AUDIO_DMA_WORDS_TOTAL];
static volatile uint32_t half_callbacks;
static volatile uint32_t full_callbacks;
static volatile uint8_t dma_error;

static void ConfigureI2SPins(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_15;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF6_SPI3;
    HAL_GPIO_Init(GPIOA, &gpio);

    gpio.Pin = GPIO_PIN_3 | GPIO_PIN_5;
    gpio.Alternate = GPIO_AF6_SPI3;
    HAL_GPIO_Init(GPIOB, &gpio);

    gpio.Pin = GPIO_PIN_4;
    gpio.Alternate = GPIO_AF7_I2S3ext;
    HAL_GPIO_Init(GPIOB, &gpio);

    gpio.Pin = GPIO_PIN_7;
    gpio.Alternate = GPIO_AF6_SPI3;
    HAL_GPIO_Init(GPIOC, &gpio);
}

static void ConfigureDMA(DMA_HandleTypeDef *dma, DMA_Stream_TypeDef *stream,
                         uint32_t channel, uint32_t direction)
{
    dma->Instance = stream;
    dma->Init.Channel = channel;
    dma->Init.Direction = direction;
    dma->Init.PeriphInc = DMA_PINC_DISABLE;
    dma->Init.MemInc = DMA_MINC_ENABLE;
    dma->Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    dma->Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    dma->Init.Mode = DMA_CIRCULAR;
    dma->Init.Priority = DMA_PRIORITY_VERY_HIGH;
    dma->Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    dma->Init.FIFOThreshold = DMA_FIFO_THRESHOLD_FULL;
    dma->Init.MemBurst = DMA_MBURST_SINGLE;
    dma->Init.PeriphBurst = DMA_PBURST_SINGLE;
    if (HAL_DMA_Init(dma) != HAL_OK)
    {
        Error_Handler();
    }
}

void HAL_I2S_MspInit(I2S_HandleTypeDef *handle)
{
    if ((handle == NULL) || (handle->Instance != SPI3))
    {
        return;
    }
    __HAL_RCC_SPI3_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();
    ConfigureI2SPins();

    ConfigureDMA(&hdma_i2s3_tx, DMA1_Stream5, DMA_CHANNEL_0,
                 DMA_MEMORY_TO_PERIPH);
    ConfigureDMA(&hdma_i2s3ext_rx, DMA1_Stream2, DMA_CHANNEL_2,
                 DMA_PERIPH_TO_MEMORY);
    __HAL_LINKDMA(handle, hdmatx, hdma_i2s3_tx);
    __HAL_LINKDMA(handle, hdmarx, hdma_i2s3ext_rx);

    HAL_NVIC_SetPriority(DMA1_Stream2_IRQn, 6U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Stream2_IRQn);
    HAL_NVIC_SetPriority(DMA1_Stream5_IRQn, 6U, 0U);
    HAL_NVIC_EnableIRQ(DMA1_Stream5_IRQn);
}

void HAL_I2S_MspDeInit(I2S_HandleTypeDef *handle)
{
    if ((handle == NULL) || (handle->Instance != SPI3))
    {
        return;
    }
    HAL_NVIC_DisableIRQ(DMA1_Stream2_IRQn);
    HAL_NVIC_DisableIRQ(DMA1_Stream5_IRQn);
    (void)HAL_DMA_DeInit(&hdma_i2s3_tx);
    (void)HAL_DMA_DeInit(&hdma_i2s3ext_rx);
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_15);
    HAL_GPIO_DeInit(GPIOB, GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5);
    HAL_GPIO_DeInit(GPIOC, GPIO_PIN_7);
    __HAL_RCC_SPI3_CLK_DISABLE();
}

static HAL_StatusTypeDef ConfigureI2SClock(void)
{
    RCC_PeriphCLKInitTypeDef clock = {0};
    clock.PeriphClockSelection = RCC_PERIPHCLK_I2S;
    clock.PLLI2S.PLLI2SN = 213U;
    clock.PLLI2S.PLLI2SR = 4U;
    return HAL_RCCEx_PeriphCLKConfig(&clock);
}

HAL_StatusTypeDef AudioCapture_Start(TaskHandle_t task_handle)
{
    if (task_handle == NULL)
    {
        return HAL_ERROR;
    }
    audio_task_handle = task_handle;
    half_callbacks = 0U;
    full_callbacks = 0U;
    dma_error = 0U;

    if (ConfigureI2SClock() != HAL_OK)
    {
        return HAL_ERROR;
    }

    hi2s3.Instance = SPI3;
    hi2s3.Init.Mode = I2S_MODE_MASTER_TX;
    hi2s3.Init.Standard = I2S_STANDARD_PHILLIPS;
    hi2s3.Init.DataFormat = I2S_DATAFORMAT_16B;
    hi2s3.Init.MCLKOutput = I2S_MCLKOUTPUT_ENABLE;
    hi2s3.Init.AudioFreq = I2S_AUDIOFREQ_16K;
    hi2s3.Init.CPOL = I2S_CPOL_LOW;
    hi2s3.Init.ClockSource = I2S_CLOCK_PLL;
    hi2s3.Init.FullDuplexMode = I2S_FULLDUPLEXMODE_ENABLE;
    if (HAL_I2S_Init(&hi2s3) != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* Zero TX data is only the clock source; receive is the codec's I2S3ext. */
    return HAL_I2SEx_TransmitReceive_DMA(&hi2s3, tx_zero_ring,
                                         (uint16_t *)(void *)rx_ring,
                                         AUDIO_DMA_WORDS_TOTAL);
}

void AudioCapture_Stop(void)
{
    if (hi2s3.State != HAL_I2S_STATE_RESET)
    {
        (void)HAL_I2S_DMAStop(&hi2s3);
        (void)HAL_I2S_DeInit(&hi2s3);
    }
    audio_task_handle = NULL;
}

const int16_t *AudioCapture_GetHalf(uint8_t half_index)
{
    return (half_index == 0U) ? &rx_ring[0] :
           (half_index == 1U) ? &rx_ring[AUDIO_DMA_WORDS_PER_HALF] : NULL;
}

uint32_t AudioCapture_GetHalfCount(void)
{
    return half_callbacks;
}

uint32_t AudioCapture_GetFullCount(void)
{
    return full_callbacks;
}

uint8_t AudioCapture_HasError(void)
{
    return dma_error;
}

uint32_t AudioCapture_GetSampleRateMilliHz(void)
{
    const uint32_t pllm = RCC->PLLCFGR & RCC_PLLCFGR_PLLM;
    const uint32_t input_hz = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLSRC) != 0U) ?
                               HSE_VALUE : HSI_VALUE;
    const uint32_t plli2sn = (RCC->PLLI2SCFGR & RCC_PLLI2SCFGR_PLLI2SN) >>
                             RCC_PLLI2SCFGR_PLLI2SN_Pos;
    const uint32_t plli2sr = (RCC->PLLI2SCFGR & RCC_PLLI2SCFGR_PLLI2SR) >>
                             RCC_PLLI2SCFGR_PLLI2SR_Pos;
    const uint32_t i2sdiv = SPI3->I2SPR & SPI_I2SPR_I2SDIV;
    const uint32_t odd = (SPI3->I2SPR & SPI_I2SPR_ODD) != 0U ? 1U : 0U;
    const uint32_t divider = (2U * i2sdiv) + odd;
    if ((pllm == 0U) || (plli2sr == 0U) || (divider == 0U))
    {
        return 0U;
    }
    const uint64_t numerator = (uint64_t)input_hz * plli2sn * 1000U;
    const uint64_t denominator = (uint64_t)pllm * plli2sr * 256U * divider;
    return (uint32_t)(numerator / denominator);
}

static void NotifyFromISR(uint32_t bit)
{
    if (audio_task_handle != NULL)
    {
        BaseType_t higher_priority_task_woken = pdFALSE;
        (void)xTaskNotifyFromISR(audio_task_handle, bit, eSetBits,
                                &higher_priority_task_woken);
        portYIELD_FROM_ISR(higher_priority_task_woken);
    }
}

void HAL_I2SEx_TxRxHalfCpltCallback(I2S_HandleTypeDef *handle)
{
    if ((handle != NULL) && (handle->Instance == SPI3))
    {
        ++half_callbacks;
        NotifyFromISR(AUDIO_NOTIFY_HALF);
    }
}

void HAL_I2SEx_TxRxCpltCallback(I2S_HandleTypeDef *handle)
{
    if ((handle != NULL) && (handle->Instance == SPI3))
    {
        ++full_callbacks;
        NotifyFromISR(AUDIO_NOTIFY_FULL);
    }
}

void HAL_I2S_ErrorCallback(I2S_HandleTypeDef *handle)
{
    if ((handle != NULL) && (handle->Instance == SPI3))
    {
        dma_error = 1U;
        NotifyFromISR(AUDIO_NOTIFY_HALF | AUDIO_NOTIFY_FULL);
    }
}

void DMA1_Stream2_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_i2s3ext_rx);
}

void DMA1_Stream5_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_i2s3_tx);
}
