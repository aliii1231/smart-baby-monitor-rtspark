/*
 * Adapted from lcd_st7789.c in
 * https://github.com/aliii1231/BCA182-Laboratory4-Activity-smart-indicator-
 * Copyright (c) 2026 Ali Tabrani Ismael. Licensed under the MIT License.
 * The FSMC bank-3 setup and ST7789 command/window primitives are adapted;
 * project pins come only from docs/hardware-facts.md.
 */
#include "lcd_st7789.h"

#include "stm32f4xx_hal.h"
#include "stm32f4xx_hal_sram.h"

#include <string.h>

#define LCD_WIDTH 240U
#define LCD_HEIGHT 240U
#define LCD_TEXT_ROWS 8U
#define LCD_TEXT_CELL_WIDTH 12U
#define LCD_TEXT_CELL_HEIGHT 16U
#define LCD_TEXT_TOP 10U
#define LCD_TEXT_PITCH 26U
#define LCD_TEXT_MAX_CHARS (LCD_WIDTH / LCD_TEXT_CELL_WIDTH)

#define LCD_COMMAND_ADDRESS 0x68000000UL
#define LCD_DATA_ADDRESS 0x68040000UL

#define LCD_COMMAND_MEMORY ((volatile uint8_t *)LCD_COMMAND_ADDRESS)
#define LCD_DATA_MEMORY ((volatile uint8_t *)LCD_DATA_ADDRESS)

#define LCD_COLOR_BLACK 0x0000U
#define LCD_COLOR_WHITE 0xFFFFU

static SRAM_HandleTypeDef lcd_sram;
static uint8_t lcd_ready;

static void LCD_WriteCommand(uint8_t command)
{
    *LCD_COMMAND_MEMORY = command;
}

static void LCD_WriteData(uint8_t data)
{
    *LCD_DATA_MEMORY = data;
}

static void LCD_WriteColor(uint16_t color)
{
    /* ST7789 RGB565 expects the high byte first on this 8-bit bus. */
    LCD_WriteData((uint8_t)(color >> 8));
    LCD_WriteData((uint8_t)color);
}

static void LCD_SetWindow(uint16_t x0, uint16_t y0,
                          uint16_t x1, uint16_t y1)
{
    LCD_WriteCommand(0x2AU);
    LCD_WriteData((uint8_t)(x0 >> 8));
    LCD_WriteData((uint8_t)x0);
    LCD_WriteData((uint8_t)(x1 >> 8));
    LCD_WriteData((uint8_t)x1);
    LCD_WriteCommand(0x2BU);
    LCD_WriteData((uint8_t)(y0 >> 8));
    LCD_WriteData((uint8_t)y0);
    LCD_WriteData((uint8_t)(y1 >> 8));
    LCD_WriteData((uint8_t)y1);
    LCD_WriteCommand(0x2CU);
}

static void LCD_ClearOnce(LCD_ST7789_DelayFunction delay_ms)
{
    LCD_SetWindow(0U, 0U, LCD_WIDTH - 1U, LCD_HEIGHT - 1U);
    for (uint16_t y = 0U; y < LCD_HEIGHT; ++y)
    {
        for (uint16_t x = 0U; x < LCD_WIDTH; ++x)
            LCD_WriteColor(LCD_COLOR_BLACK);
        if (delay_ms != 0 && (y % 16U) == 15U)
            delay_ms(1U);
    }
}

static void LCD_ConfigurePins(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    __HAL_RCC_FSMC_CLK_ENABLE();

    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_4 | GPIO_PIN_5 |
               GPIO_PIN_13 | GPIO_PIN_14 | GPIO_PIN_15;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF12_FSMC;
    HAL_GPIO_Init(GPIOD, &gpio);

    gpio.Pin = GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10;
    HAL_GPIO_Init(GPIOE, &gpio);

    gpio.Pin = GPIO_PIN_10;
    HAL_GPIO_Init(GPIOG, &gpio);

    gpio.Pin = GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(GPIOD, &gpio);

    gpio.Pin = GPIO_PIN_9;
    HAL_GPIO_Init(GPIOF, &gpio);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_9, GPIO_PIN_RESET);
}

static HAL_StatusTypeDef LCD_FSMCInit(void)
{
    FSMC_NORSRAM_TimingTypeDef timing = {0};
    memset(&lcd_sram, 0, sizeof(lcd_sram));

    lcd_sram.Instance = FSMC_NORSRAM_DEVICE;
    lcd_sram.Extended = FSMC_NORSRAM_EXTENDED_DEVICE;
    lcd_sram.Init.NSBank = FSMC_NORSRAM_BANK3;
    lcd_sram.Init.DataAddressMux = FSMC_DATA_ADDRESS_MUX_DISABLE;
    lcd_sram.Init.MemoryType = FSMC_MEMORY_TYPE_SRAM;
    lcd_sram.Init.MemoryDataWidth = FSMC_NORSRAM_MEM_BUS_WIDTH_8;
    lcd_sram.Init.BurstAccessMode = FSMC_BURST_ACCESS_MODE_DISABLE;
    lcd_sram.Init.WaitSignalPolarity = FSMC_WAIT_SIGNAL_POLARITY_LOW;
    lcd_sram.Init.WrapMode = FSMC_WRAP_MODE_DISABLE;
    lcd_sram.Init.WaitSignalActive = FSMC_WAIT_TIMING_BEFORE_WS;
    lcd_sram.Init.WriteOperation = FSMC_WRITE_OPERATION_ENABLE;
    lcd_sram.Init.WaitSignal = FSMC_WAIT_SIGNAL_DISABLE;
    lcd_sram.Init.ExtendedMode = FSMC_EXTENDED_MODE_DISABLE;
    lcd_sram.Init.AsynchronousWait = FSMC_ASYNCHRONOUS_WAIT_DISABLE;
    lcd_sram.Init.WriteBurst = FSMC_WRITE_BURST_DISABLE;
    lcd_sram.Init.PageSize = FSMC_PAGE_SIZE_NONE;

    /* Conservative timings relative to the 8 MHz HSE / 168 MHz HCLK setup.
     * Panel write timing still requires verification on the board. */
    timing.AddressSetupTime = 4U;
    timing.AddressHoldTime = 2U;
    timing.DataSetupTime = 12U;
    timing.BusTurnAroundDuration = 2U;
    timing.CLKDivision = 2U;
    timing.DataLatency = 2U;
    timing.AccessMode = FSMC_ACCESS_MODE_A;
    return HAL_SRAM_Init(&lcd_sram, &timing, 0);
}

static const uint8_t *LCD_Glyph(char character)
{
    static const uint8_t font[40][5] = {
        {0x3EU,0x51U,0x49U,0x45U,0x3EU}, /* 0 */
        {0x00U,0x42U,0x7FU,0x40U,0x00U}, /* 1 */
        {0x62U,0x51U,0x49U,0x49U,0x46U}, /* 2 */
        {0x22U,0x49U,0x49U,0x49U,0x36U}, /* 3 */
        {0x18U,0x14U,0x12U,0x7FU,0x10U}, /* 4 */
        {0x2FU,0x49U,0x49U,0x49U,0x31U}, /* 5 */
        {0x3EU,0x49U,0x49U,0x49U,0x32U}, /* 6 */
        {0x01U,0x71U,0x09U,0x05U,0x03U}, /* 7 */
        {0x36U,0x49U,0x49U,0x49U,0x36U}, /* 8 */
        {0x26U,0x49U,0x49U,0x49U,0x3EU}, /* 9 */
        {0x7EU,0x11U,0x11U,0x11U,0x7EU}, /* A */
        {0x7FU,0x49U,0x49U,0x49U,0x36U}, /* B */
        {0x3EU,0x41U,0x41U,0x41U,0x22U}, /* C */
        {0x7FU,0x41U,0x41U,0x22U,0x1CU}, /* D */
        {0x7FU,0x49U,0x49U,0x49U,0x41U}, /* E */
        {0x7FU,0x09U,0x09U,0x09U,0x01U}, /* F */
        {0x3EU,0x41U,0x49U,0x49U,0x7AU}, /* G */
        {0x7FU,0x08U,0x08U,0x08U,0x7FU}, /* H */
        {0x00U,0x41U,0x7FU,0x41U,0x00U}, /* I */
        {0x20U,0x40U,0x41U,0x3FU,0x01U}, /* J */
        {0x7FU,0x08U,0x14U,0x22U,0x41U}, /* K */
        {0x7FU,0x40U,0x40U,0x40U,0x40U}, /* L */
        {0x7FU,0x02U,0x0CU,0x02U,0x7FU}, /* M */
        {0x7FU,0x04U,0x08U,0x10U,0x7FU}, /* N */
        {0x3EU,0x41U,0x41U,0x41U,0x3EU}, /* O */
        {0x7FU,0x09U,0x09U,0x09U,0x06U}, /* P */
        {0x3EU,0x41U,0x51U,0x21U,0x5EU}, /* Q */
        {0x7FU,0x09U,0x19U,0x29U,0x46U}, /* R */
        {0x46U,0x49U,0x49U,0x49U,0x31U}, /* S */
        {0x01U,0x01U,0x7FU,0x01U,0x01U}, /* T */
        {0x3FU,0x40U,0x40U,0x40U,0x3FU}, /* U */
        {0x1FU,0x20U,0x40U,0x20U,0x1FU}, /* V */
        {0x7FU,0x20U,0x18U,0x20U,0x7FU}, /* W */
        {0x63U,0x14U,0x08U,0x14U,0x63U}, /* X */
        {0x03U,0x04U,0x78U,0x04U,0x03U}, /* Y */
        {0x61U,0x51U,0x49U,0x45U,0x43U}, /* Z */
        {0x00U,0x36U,0x36U,0x00U,0x00U}, /* : */
        {0x00U,0x60U,0x60U,0x00U,0x00U}, /* . */
        {0x08U,0x08U,0x08U,0x08U,0x08U}, /* - */
        {0x63U,0x13U,0x08U,0x64U,0x63U}, /* % */
    };
    static const uint8_t blank[5] = {0U, 0U, 0U, 0U, 0U};

    if (character >= '0' && character <= '9')
        return font[(uint8_t)(character - '0')];
    if (character >= 'A' && character <= 'Z')
        return font[10U + (uint8_t)(character - 'A')];
    if (character == ':') return font[36];
    if (character == '.') return font[37];
    if (character == '-') return font[38];
    if (character == '%') return font[39];
    return blank;
}

static void LCD_DrawPixelInCurrentWindow(uint16_t color)
{
    LCD_WriteColor(color);
}

uint8_t LCD_ST7789_Initialize(LCD_ST7789_DelayFunction delay_ms)
{
    LCD_ConfigurePins();
    if (LCD_FSMCInit() != HAL_OK)
        return 0U;

    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_RESET);
    if (delay_ms != 0) delay_ms(10U);
    HAL_GPIO_WritePin(GPIOD, GPIO_PIN_3, GPIO_PIN_SET);
    if (delay_ms != 0) delay_ms(120U);

    LCD_WriteCommand(0x11U); /* Sleep out */
    if (delay_ms != 0) delay_ms(120U);
    LCD_WriteCommand(0x3AU); /* RGB565 */
    LCD_WriteData(0x05U);
    LCD_WriteCommand(0x36U); /* panel orientation defaults */
    LCD_WriteData(0x00U);
    LCD_WriteCommand(0x21U); /* display inversion on, per Lab 4 driver */
    LCD_WriteCommand(0x29U); /* Display on */
    if (delay_ms != 0) delay_ms(20U);

    lcd_ready = 1U;
    LCD_ClearOnce(delay_ms);
    HAL_GPIO_WritePin(GPIOF, GPIO_PIN_9, GPIO_PIN_SET);
    return 1U;
}

void LCD_ST7789_DrawStatusRow(uint8_t row, const char *text)
{
    if (lcd_ready == 0U || row >= LCD_TEXT_ROWS || text == 0)
        return;

    size_t text_length = strlen(text);
    if (text_length > LCD_TEXT_MAX_CHARS)
        text_length = LCD_TEXT_MAX_CHARS;
    const uint16_t top = (uint16_t)(LCD_TEXT_TOP + row * LCD_TEXT_PITCH);
    LCD_SetWindow(0U, top, LCD_WIDTH - 1U,
                  (uint16_t)(top + LCD_TEXT_CELL_HEIGHT - 1U));

    for (uint8_t y = 0U; y < LCD_TEXT_CELL_HEIGHT; ++y)
    {
        const uint8_t glyph_y = (uint8_t)(y / 2U);
        for (uint16_t x = 0U; x < LCD_WIDTH; ++x)
        {
            const size_t character_index = x / LCD_TEXT_CELL_WIDTH;
            uint8_t lit = 0U;
            if (character_index < text_length)
            {
                const uint8_t glyph_x = (uint8_t)(
                    (x % LCD_TEXT_CELL_WIDTH) / 2U);
                if (glyph_x < 5U && glyph_y < 7U)
                {
                    const uint8_t *glyph = LCD_Glyph(text[character_index]);
                    lit = (uint8_t)((glyph[glyph_x] >> glyph_y) & 1U);
                }
            }
            LCD_DrawPixelInCurrentWindow(
                lit != 0U ? LCD_COLOR_WHITE : LCD_COLOR_BLACK);
        }
    }
}
