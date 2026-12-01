/**
 ******************************************************************************
 * @file    rc522.h
 * @brief   Header file for MFRC522 RFID reader driver via STM32 HAL SPI
 ******************************************************************************
 */

#ifndef __RC522_H
#define __RC522_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

/* Cấu hình chân CS và RST cho RC522 */
#define RC522_CS_PORT       GPIOA
#define RC522_CS_PIN        GPIO_PIN_4

#define RC522_RST_PORT      GPIOB
#define RC522_RST_PIN       GPIO_PIN_0

/* Trạng thái trả về của RC522 */
typedef enum {
    MI_OK = 0,
    MI_NOTAGERR = 1,
    MI_ERR = 2
} TM_MFRC522_Status_t;

/* Các lệnh của MFRC522 */
#define PCD_IDLE              0x00
#define PCD_AUTHENT           0x0E
#define PCD_RECEIVE           0x08
#define PCD_TRANSMIT          0x04
#define PCD_TRANSCEIVE        0x0C
#define PCD_RESETPHASE        0x0F
#define PCD_CALCCRC           0x03

/* Các lệnh PICC (Thẻ) */
#define PICC_REQIDL           0x26
#define PICC_REQALL           0x52
#define PICC_ANTICOLL         0x93
#define PICC_SEALECTTAG       0x93
#define PICC_AUTHENT1A        0x60
#define PICC_AUTHENT1B        0x61
#define PICC_READ             0x30
#define PICC_WRITE            0xA0
#define PICC_DECREMENT        0xC0
#define PICC_INCREMENT        0xC1
#define PICC_RESTORE          0xC2
#define PICC_TRANSFER         0xB0
#define PICC_HALT             0x50

/* Thanh ghi của MFRC522 */
#define CommandReg            0x01
#define CommIEnReg            0x02
#define DivIEnReg             0x03
#define CommIrqReg            0x04
#define DivIrqReg             0x05
#define ErrorReg              0x06
#define Status1Reg            0x07
#define Status2Reg            0x08
#define FIFODataReg           0x09
#define FIFOLevelReg          0x0A
#define WaterLevelReg         0x0B
#define ControlReg            0x0C
#define BitFramingReg         0x0D
#define CollReg               0x0E
#define ModeReg               0x11
#define TxModeReg             0x12
#define RxModeReg             0x13
#define TxControlReg          0x14
#define TxAutoReg             0x15
#define TxSelReg              0x16
#define RxSelReg              0x17
#define RxThresholdReg        0x18
#define DemodReg              0x19
#define FelNFC1Reg            0x1A
#define FelNFC2Reg            0x1B
#define MifNFCReg             0x1C
#define ManualRCVReg          0x1D
#define TypeBReg              0x1E
#define SerialSpeedReg        0x1F
#define CRCResultRegM         0x21
#define CRCResultRegL         0x22
#define ModWidthReg           0x24
#define RFCfgReg              0x26
#define GsNReg                0x27
#define CWGsPReg              0x28
#define ModGsPReg             0x29
#define TModeReg              0x2A
#define TPrescalerReg         0x2B
#define TReloadRegH           0x2C
#define TReloadRegL           0x2D
#define TCounterValRegH       0x2E
#define TCounterValRegL       0x2F

/* Khai báo hàm */
void TM_MFRC522_Init(SPI_HandleTypeDef* hspi);
TM_MFRC522_Status_t TM_MFRC522_Check(uint8_t* id);
TM_MFRC522_Status_t TM_MFRC522_Compare(uint8_t* CardID, uint8_t* CompareID);
void TM_MFRC522_Halt(void);

#ifdef __cplusplus
}
#endif

#endif /* __RC522_H */

