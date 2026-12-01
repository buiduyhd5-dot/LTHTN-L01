/**
 ******************************************************************************
 * @file    ds3231.h
 * @brief   Header file for DS3231 Real-Time Clock driver via STM32 HAL I2C
 ******************************************************************************
 */

#ifndef __DS3231_H
#define __DS3231_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

#define DS3231_I2C_ADDR         (0x68 << 1)

typedef struct {
    uint8_t seconds;
    uint8_t minutes;
    uint8_t hours;
    uint8_t dayOfWeek; // 1 = Sunday, 2 = Monday, ...
    uint8_t date;
    uint8_t month;
    uint16_t year;
} DS3231_Time_t;

void DS3231_Init(I2C_HandleTypeDef* hi2c);
HAL_StatusTypeDef DS3231_GetTime(DS3231_Time_t* dt);
HAL_StatusTypeDef DS3231_SetTime(DS3231_Time_t* dt);
HAL_StatusTypeDef DS3231_SetFromCompilerTime(void);

#ifdef __cplusplus
}
#endif

#endif /* __DS3231_H */

