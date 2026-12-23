#include "display_task.h"

#include "display_status.h"
#include "lcd_st7789.h"
#include "usart1_log.h"

#include "task.h"

#include <string.h>

#define DISPLAY_UPDATE_PERIOD_MS 1000U

static void DisplayDelayMs(uint32_t milliseconds)
{
    vTaskDelay(pdMS_TO_TICKS(milliseconds));
}

static uint32_t TickToMilliseconds(TickType_t ticks)
{
    return (uint32_t)(((uint64_t)ticks * 1000U) / configTICK_RATE_HZ);
}

void DisplayTask(void *argument)
{
    QueueHandle_t status_queue = (QueueHandle_t)argument;
    DisplayStatus status;
    char lines[DISPLAY_STATUS_ROW_COUNT][DISPLAY_STATUS_LINE_CAPACITY] = {{0}};
    char drawn_lines[DISPLAY_STATUS_ROW_COUNT][DISPLAY_STATUS_LINE_CAPACITY] = {{0}};
    TickType_t last_wake = xTaskGetTickCount();

    if (status_queue == NULL ||
        LCD_ST7789_Initialize(DisplayDelayMs) == 0U)
    {
        USART1_Log("LCD initialization failed; display remains unavailable");
        for (;;)
            vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(DISPLAY_UPDATE_PERIOD_MS));
    }
    USART1_Log("LCD ST7789V3 ready");

    last_wake = xTaskGetTickCount();
    for (;;)
    {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(DISPLAY_UPDATE_PERIOD_MS));
        if (xQueuePeek(status_queue, &status, 0U) != pdPASS)
            continue;

        DisplayStatus_Format(&status,
                             TickToMilliseconds(xTaskGetTickCount()), lines);
        for (uint8_t row = 0U; row < DISPLAY_STATUS_ROW_COUNT; ++row)
        {
            if (strcmp(lines[row], drawn_lines[row]) != 0)
            {
                LCD_ST7789_DrawStatusRow(row, lines[row]);
                const size_t length = strlen(lines[row]);
                memcpy(drawn_lines[row], lines[row], length + 1U);
            }
        }
    }
}
