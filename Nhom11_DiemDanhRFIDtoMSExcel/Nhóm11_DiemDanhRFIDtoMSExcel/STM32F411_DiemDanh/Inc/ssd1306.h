/**
 ******************************************************************************
 * @file    ssd1306.h
 * @brief   Header file for SSD1306 OLED (128x64) I2C driver
 ******************************************************************************
 */

#ifndef __SSD1306_H
#define __SSD1306_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"
#include "ssd1306_fonts.h"

#define SSD1306_I2C_ADDR        (0x3C << 1)
#define SSD1306_WIDTH           128
#define SSD1306_HEIGHT          64

typedef enum {
    SSD1306_COLOR_BLACK = 0x00, /*!< Black color, no pixel */
    SSD1306_COLOR_WHITE = 0x01  /*!< Pixel is set. Color depends on OLED */
} SSD1306_COLOR_t;

void ssd1306_Init(I2C_HandleTypeDef* hi2c);
void ssd1306_Fill(SSD1306_COLOR_t Color);
void ssd1306_UpdateScreen(void);
void ssd1306_DrawPixel(uint8_t x, uint8_t y, SSD1306_COLOR_t color);
char ssd1306_WriteChar(char ch, FontDef Font, SSD1306_COLOR_t color);
char ssd1306_WriteString(char* str, FontDef Font, SSD1306_COLOR_t color);
void ssd1306_SetCursor(uint8_t x, uint8_t y);
void ssd1306_Clear(void);

#ifdef __cplusplus
}
#endif

#endif /* __SSD1306_H */

