#include "ssd1306.h"
#include <string.h>

static I2C_HandleTypeDef* ssd1306_hi2c;
static uint8_t ssd1306_addr = 0x78;
static uint8_t SSD1306_Buffer[SSD1306_WIDTH * SSD1306_HEIGHT / 8];

typedef struct {
    uint16_t CurrentX;
    uint16_t CurrentY;
    uint8_t Inverted;
    uint8_t Initialized;
} SSD1306_t;

static SSD1306_t SSD1306;

static void ssd1306_WriteCommand(uint8_t byte) {
    HAL_I2C_Mem_Write(ssd1306_hi2c, ssd1306_addr, 0x00, 1, &byte, 1, 100);
}

void ssd1306_Init(I2C_HandleTypeDef* hi2c) {
    ssd1306_hi2c = hi2c;

    // Thu do dia chi I2C cua man hinh (0x3C hoac 0x3D)
    if (HAL_I2C_IsDeviceReady(ssd1306_hi2c, (0x3C << 1), 2, 50) == HAL_OK) {
        ssd1306_addr = (0x3C << 1);
    } else if (HAL_I2C_IsDeviceReady(ssd1306_hi2c, (0x3D << 1), 2, 50) == HAL_OK) {
        ssd1306_addr = (0x3D << 1);
    }

    HAL_Delay(50);

    // Cau hinh khoi tao OLED SSD1306 128x64
    ssd1306_WriteCommand(0xAE); // tat man hinh
    ssd1306_WriteCommand(0x20);
    ssd1306_WriteCommand(0x00); // che do dia chi ngang
    ssd1306_WriteCommand(0xB0);
    ssd1306_WriteCommand(0xC8); // quet doc (lat dung chieu)
    ssd1306_WriteCommand(0x00);
    ssd1306_WriteCommand(0x10);
    ssd1306_WriteCommand(0x40);
    ssd1306_WriteCommand(0x81); // chinh do sang
    ssd1306_WriteCommand(0xFF);
    ssd1306_WriteCommand(0xA1); // quet ngang
    ssd1306_WriteCommand(0xA6); // hien thi binh thuong
    ssd1306_WriteCommand(0xA8);
    ssd1306_WriteCommand(0x3F);
    ssd1306_WriteCommand(0xA4);
    ssd1306_WriteCommand(0xD3);
    ssd1306_WriteCommand(0x00);
    ssd1306_WriteCommand(0xD5);
    ssd1306_WriteCommand(0xF0);
    ssd1306_WriteCommand(0xD9);
    ssd1306_WriteCommand(0x22);
    ssd1306_WriteCommand(0xDA);
    ssd1306_WriteCommand(0x12);
    ssd1306_WriteCommand(0xDB);
    ssd1306_WriteCommand(0x20);
    ssd1306_WriteCommand(0x8D); // bat nguon bom ap OLED
    ssd1306_WriteCommand(0x14);
    ssd1306_WriteCommand(0xAF); // bat man hinh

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

        HAL_I2C_Mem_Write(ssd1306_hi2c, ssd1306_addr, 0x40, 1, &SSD1306_Buffer[SSD1306_WIDTH * i], SSD1306_WIDTH, 100);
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
    if (SSD1306_WIDTH <= (SSD1306.CurrentX + Font.FontWidth) ||
        SSD1306_HEIGHT <= (SSD1306.CurrentY + Font.FontHeight)) {
        return 0;
    }

    if (ch < 32 || ch > 126) {
        ch = ' ';
    }

    for (uint32_t col = 0; col < Font.FontWidth; col++) {
        uint16_t b = Font.data[(ch - 32) * Font.FontWidth + col];
        for (uint32_t row = 0; row < Font.FontHeight; row++) {
            if ((b >> row) & 0x01) {
                ssd1306_DrawPixel(SSD1306.CurrentX + col, SSD1306.CurrentY + row, color);
            } else {
                ssd1306_DrawPixel(SSD1306.CurrentX + col, SSD1306.CurrentY + row, (SSD1306_COLOR_t)!color);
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
