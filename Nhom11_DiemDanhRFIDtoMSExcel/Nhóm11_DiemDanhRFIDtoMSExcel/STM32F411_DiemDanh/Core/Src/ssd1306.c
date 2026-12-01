/**
 ******************************************************************************
 * @file    ssd1306.c
 * @brief   Source file for SSD1306 OLED (128x64) I2C driver
 ******************************************************************************
 */

#include "ssd1306.h"
#include <string.h>

static I2C_HandleTypeDef* ssd1306_hi2c;
static uint8_t SSD1306_Buffer[SSD1306_WIDTH * SSD1306_HEIGHT / 8];

typedef struct {
    uint16_t CurrentX;
    uint16_t CurrentY;
    uint8_t Inverted;
    uint8_t Initialized;
} SSD1306_t;

static SSD1306_t SSD1306;

static void ssd1306_WriteCommand(uint8_t byte) {
    HAL_I2C_Mem_Write(ssd1306_hi2c, SSD1306_I2C_ADDR, 0x00, 1, &byte, 1, 100);
}

void ssd1306_Init(I2C_HandleTypeDef* hi2c) {
    ssd1306_hi2c = hi2c;

    HAL_Delay(100);

    /* Khởi tạo chuỗi lệnh cấu hình SSD1306 128x64 */
    ssd1306_WriteCommand(0xAE); // Tắt màn hình
    ssd1306_WriteCommand(0x20); // Đặt chế độ định địa chỉ bộ nhớ
    ssd1306_WriteCommand(0x00); // 00: Chế độ định địa chỉ theo chiều ngang
    ssd1306_WriteCommand(0xB0); // Đặt địa chỉ bắt đầu trang cho chế độ định địa chỉ trang
    ssd1306_WriteCommand(0xC8); // Đặt hướng quét COM (C8: lật ngược, C0: bình thường)
    ssd1306_WriteCommand(0x00); // Đặt địa chỉ cột thấp
    ssd1306_WriteCommand(0x10); // Đặt địa chỉ cột cao
    ssd1306_WriteCommand(0x40); // Đặt dòng bắt đầu hiển thị
    ssd1306_WriteCommand(0x81); // Đặt điều khiển độ tương phản
    ssd1306_WriteCommand(0xFF);
    ssd1306_WriteCommand(0xA1); // Đặt ánh xạ lại phân đoạn (A1: bình thường, A0: đảo chiều)
    ssd1306_WriteCommand(0xA6); // Đặt hiển thị bình thường (A6: bình thường, A7: nghịch đảo)
    ssd1306_WriteCommand(0xA8); // Đặt tỷ lệ ghép kênh
    ssd1306_WriteCommand(0x3F); // 1/64 duty
    ssd1306_WriteCommand(0xA4); // Đầu ra theo nội dung RAM
    ssd1306_WriteCommand(0xD3); // Đặt độ lệch hiển thị
    ssd1306_WriteCommand(0x00); // Không lệch
    ssd1306_WriteCommand(0xD5); // Đặt tỷ lệ chia xung/tần số dao động
    ssd1306_WriteCommand(0xF0); // Tỷ lệ chia
    ssd1306_WriteCommand(0xD9); // Đặt thời gian sạc trước
    ssd1306_WriteCommand(0x22);
    ssd1306_WriteCommand(0xDA); // Đặt cấu hình chân phần cứng COM
    ssd1306_WriteCommand(0x12);
    ssd1306_WriteCommand(0xDB); // Đặt vcomh
    ssd1306_WriteCommand(0x20); // 0.77xVcc
    ssd1306_WriteCommand(0x8D); // Bật bơm điện tích (Charge Pump)
    ssd1306_WriteCommand(0x14);
    ssd1306_WriteCommand(0xAF); // Bật màn hình

    ssd1306_Fill(SSD1306_COLOR_BLACK);
    ssd1306_UpdateScreen();

    SSD1306.CurrentX = 0;
    SSD1306.CurrentY = 0;
    SSD1306.Initialized = 1;
}

void ssd1306_Fill(SSD1306_COLOR_t Color) {
    memset(SSD1306_Buffer, (Color == SSD1306_COLOR_BLACK) ? 0x00 : 0xFF, sizeof(SSD1306_Buffer));
}

void ssd1306_Clear(void) {
    ssd1306_Fill(SSD1306_COLOR_BLACK);
    ssd1306_UpdateScreen();
}

void ssd1306_UpdateScreen(void) {
    for (uint8_t i = 0; i < 8; i++) {
        ssd1306_WriteCommand(0xB0 + i);
        ssd1306_WriteCommand(0x00);
        ssd1306_WriteCommand(0x10);

        HAL_I2C_Mem_Write(ssd1306_hi2c, SSD1306_I2C_ADDR, 0x40, 1, &SSD1306_Buffer[SSD1306_WIDTH * i], SSD1306_WIDTH, 100);
    }
}

void ssd1306_DrawPixel(uint8_t x, uint8_t y, SSD1306_COLOR_t color) {
    if (x >= SSD1306_WIDTH || y >= SSD1306_HEIGHT) {
        return;
    }

    if (color == SSD1306_COLOR_WHITE) {
        SSD1306_Buffer[x + (y / 8) * SSD1306_WIDTH] |= 1 << (y % 8);
    } else {
        SSD1306_Buffer[x + (y / 8) * SSD1306_WIDTH] &= ~(1 << (y % 8));
    }
}

char ssd1306_WriteChar(char ch, FontDef Font, SSD1306_COLOR_t color) {
    uint32_t i, b, j;

    if (SSD1306_WIDTH <= (SSD1306.CurrentX + Font.FontWidth) ||
        SSD1306_HEIGHT <= (SSD1306.CurrentY + Font.FontHeight)) {
        return 0;
    }

    if (ch < 32 || ch > 126) {
        ch = ' ';
    }

    for (i = 0; i < Font.FontHeight; i++) {
        b = Font.data[(ch - 32) * Font.FontHeight + i];
        for (j = 0; j < Font.FontWidth; j++) {
            if ((b << j) & 0x8000) {
                ssd1306_DrawPixel(SSD1306.CurrentX + j, (SSD1306.CurrentY + i), (SSD1306_COLOR_t)color);
            } else {
                ssd1306_DrawPixel(SSD1306.CurrentX + j, (SSD1306.CurrentY + i), (SSD1306_COLOR_t)!color);
            }
        }
    }

    SSD1306.CurrentX += Font.FontWidth;
    return ch;
}

char ssd1306_WriteString(char* str, FontDef Font, SSD1306_COLOR_t color) {
    while (*str) {
        if (ssd1306_WriteChar(*str, Font, color) != *str) {
            return *str;
        }
        str++;
    }
    return *str;
}

void ssd1306_SetCursor(uint8_t x, uint8_t y) {
    SSD1306.CurrentX = x;
    SSD1306.CurrentY = y;
}

