#ifndef LCD_ST7789_H
#define LCD_ST7789_H

#include <stdint.h>

typedef void (*LCD_ST7789_DelayFunction)(uint32_t milliseconds);

uint8_t LCD_ST7789_Initialize(LCD_ST7789_DelayFunction delay_ms);
void LCD_ST7789_DrawStatusRow(uint8_t row, const char *text);

#endif /* LCD_ST7789_H */
