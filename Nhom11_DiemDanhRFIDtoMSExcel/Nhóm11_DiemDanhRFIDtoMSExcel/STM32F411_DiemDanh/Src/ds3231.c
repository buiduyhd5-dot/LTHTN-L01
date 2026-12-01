/**
 ******************************************************************************
 * @file    ds3231.c
 * @brief   Source file for DS3231 Real-Time Clock driver via STM32 HAL I2C
 ******************************************************************************
 */

#include "ds3231.h"
#include <stdio.h>
#include <string.h>

static I2C_HandleTypeDef* ds3231_hi2c;

static uint8_t BCDToDec(uint8_t val) {
    return ((val / 16 * 10) + (val % 16));
}

static uint8_t DecToBCD(uint8_t val) {
    return ((val / 10 * 16) + (val % 10));
}

void DS3231_Init(I2C_HandleTypeDef* hi2c) {
    ds3231_hi2c = hi2c;
}

HAL_StatusTypeDef DS3231_GetTime(DS3231_Time_t* dt) {
    uint8_t buffer[7];
    uint8_t reg = 0x00;

    HAL_StatusTypeDef status = HAL_I2C_Master_Transmit(ds3231_hi2c, DS3231_I2C_ADDR, &reg, 1, 100);
    if (status != HAL_OK) return status;

    status = HAL_I2C_Master_Receive(ds3231_hi2c, DS3231_I2C_ADDR, buffer, 7, 100);
    if (status != HAL_OK) return status;

    dt->seconds   = BCDToDec(buffer[0] & 0x7F);
    dt->minutes   = BCDToDec(buffer[1] & 0x7F);
    dt->hours     = BCDToDec(buffer[2] & 0x3F);
    dt->dayOfWeek = BCDToDec(buffer[3] & 0x07);
    dt->date      = BCDToDec(buffer[4] & 0x3F);
    dt->month     = BCDToDec(buffer[5] & 0x1F);
    dt->year      = 2000 + BCDToDec(buffer[6]);

    return HAL_OK;
}

HAL_StatusTypeDef DS3231_SetTime(DS3231_Time_t* dt) {
    uint8_t buffer[8];
    buffer[0] = 0x00;
    buffer[1] = DecToBCD(dt->seconds);
    buffer[2] = DecToBCD(dt->minutes);
    buffer[3] = DecToBCD(dt->hours);
    buffer[4] = DecToBCD(dt->dayOfWeek);
    buffer[5] = DecToBCD(dt->date);
    buffer[6] = DecToBCD(dt->month);
    buffer[7] = DecToBCD(dt->year % 100);

    return HAL_I2C_Master_Transmit(ds3231_hi2c, DS3231_I2C_ADDR, buffer, 8, 100);
}

HAL_StatusTypeDef DS3231_SetFromCompilerTime(void) {
    char s_month[5] = {0};
    int month = 1, day = 1, year = 2026;
    int hour = 0, minute = 0, second = 0;
    static const char month_names[] = "JanFebMarAprMayJunJulAugSepOctNovDec";

    sscanf(__DATE__, "%s %d %d", s_month, &day, &year);
    sscanf(__TIME__, "%d:%d:%d", &hour, &minute, &second);

    char *p = strstr(month_names, s_month);
    if (p != NULL) {
        month = (int)(p - month_names) / 3 + 1;
    }

    // Cong bu 8 giay do do tre qua trinh bien dich va nap ST-Link xuong chip
    second += 8;
    if (second >= 60) {
        second -= 60;
        minute++;
        if (minute >= 60) {
            minute -= 60;
            hour = (hour + 1) % 24;
        }
    }

    DS3231_Time_t t;
    t.seconds   = (uint8_t)second;
    t.minutes   = (uint8_t)minute;
    t.hours     = (uint8_t)hour;
    t.dayOfWeek = 1;
    t.date      = (uint8_t)day;
    t.month     = (uint8_t)month;
    t.year      = (uint16_t)year;

    return DS3231_SetTime(&t);
}

