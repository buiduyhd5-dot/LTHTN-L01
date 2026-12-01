/**
 ******************************************************************************
 * @file    rc522.c
 * @brief   Source file for MFRC522 RFID reader driver via STM32 HAL SPI
 ******************************************************************************
 */

#include "rc522.h"

static SPI_HandleTypeDef* mfrc522_hspi;

static void TM_MFRC522_WriteRegister(uint8_t addr, uint8_t val) {
    uint8_t tx_data[2];
    tx_data[0] = (addr << 1) & 0x7E;
    tx_data[1] = val;

    HAL_GPIO_WritePin(RC522_CS_PORT, RC522_CS_PIN, GPIO_PIN_RESET);
    HAL_SPI_Transmit(mfrc522_hspi, tx_data, 2, 100);
    HAL_GPIO_WritePin(RC522_CS_PORT, RC522_CS_PIN, GPIO_PIN_SET);
}

static uint8_t TM_MFRC522_ReadRegister(uint8_t addr) {
    uint8_t tx_data[2];
    uint8_t rx_data[2];

    tx_data[0] = ((addr << 1) & 0x7E) | 0x80;
    tx_data[1] = 0x00;

    HAL_GPIO_WritePin(RC522_CS_PORT, RC522_CS_PIN, GPIO_PIN_RESET);
    HAL_SPI_TransmitReceive(mfrc522_hspi, tx_data, rx_data, 2, 100);
    HAL_GPIO_WritePin(RC522_CS_PORT, RC522_CS_PIN, GPIO_PIN_SET);

    return rx_data[1];
}

static void TM_MFRC522_SetBitMask(uint8_t reg, uint8_t mask) {
    TM_MFRC522_WriteRegister(reg, TM_MFRC522_ReadRegister(reg) | mask);
}

static void TM_MFRC522_ClearBitMask(uint8_t reg, uint8_t mask) {
    TM_MFRC522_WriteRegister(reg, TM_MFRC522_ReadRegister(reg) & (~mask));
}

static void TM_MFRC522_AntennaOn(void) {
    uint8_t temp = TM_MFRC522_ReadRegister(TxControlReg);
    if (!(temp & 0x03)) {
        TM_MFRC522_SetBitMask(TxControlReg, 0x03);
    }
}

static void TM_MFRC522_Reset(void) {
    TM_MFRC522_WriteRegister(CommandReg, PCD_RESETPHASE);
}

void TM_MFRC522_Init(SPI_HandleTypeDef* hspi) {
    mfrc522_hspi = hspi;

    // keo chan RST len muc cao de bat module
    HAL_GPIO_WritePin(RC522_RST_PORT, RC522_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(10);
    HAL_GPIO_WritePin(RC522_CS_PORT, RC522_CS_PIN, GPIO_PIN_SET);

    TM_MFRC522_Reset();

    TM_MFRC522_WriteRegister(TModeReg, 0x8D);
    TM_MFRC522_WriteRegister(TPrescalerReg, 0x3E);
    TM_MFRC522_WriteRegister(TReloadRegL, 30);
    TM_MFRC522_WriteRegister(TReloadRegH, 0);
    TM_MFRC522_WriteRegister(TxAutoReg, 0x40);
    TM_MFRC522_WriteRegister(ModeReg, 0x3D);

    TM_MFRC522_AntennaOn();
}

static TM_MFRC522_Status_t TM_MFRC522_ToCard(uint8_t command, uint8_t* sendData, uint8_t sendLen, uint8_t* backData, uint16_t* backLen) {
    TM_MFRC522_Status_t status = MI_ERR;
    uint8_t irqEn = 0x00;
    uint8_t waitIRq = 0x00;
    uint8_t lastBits;
    uint8_t n;
    uint16_t i;

    switch (command) {
        case PCD_AUTHENT:
            irqEn = 0x12;
            waitIRq = 0x10;
            break;
        case PCD_TRANSCEIVE:
            irqEn = 0x77;
            waitIRq = 0x30;
            break;
        default:
            break;
    }

    TM_MFRC522_WriteRegister(CommIEnReg, irqEn | 0x80);
    TM_MFRC522_ClearBitMask(CommIrqReg, 0x80);
    TM_MFRC522_SetBitMask(FIFOLevelReg, 0x80);
    TM_MFRC522_WriteRegister(CommandReg, PCD_IDLE);

    for (i = 0; i < sendLen; i++) {
        TM_MFRC522_WriteRegister(FIFODataReg, sendData[i]);
    }

    TM_MFRC522_WriteRegister(CommandReg, command);
    if (command == PCD_TRANSCEIVE) {
        TM_MFRC522_SetBitMask(BitFramingReg, 0x80);
    }

    i = 2000;
    do {
        n = TM_MFRC522_ReadRegister(CommIrqReg);
        i--;
    } while ((i != 0) && !(n & 0x01) && !(n & waitIRq));

    TM_MFRC522_ClearBitMask(BitFramingReg, 0x80);

    if (i != 0) {
        if (!(TM_MFRC522_ReadRegister(ErrorReg) & 0x1B)) {
            status = MI_OK;
            if (n & irqEn & 0x01) {
                status = MI_NOTAGERR;
            }
            if (command == PCD_TRANSCEIVE) {
                n = TM_MFRC522_ReadRegister(FIFOLevelReg);
                lastBits = TM_MFRC522_ReadRegister(ControlReg) & 0x07;
                if (lastBits) {
                    *backLen = (n - 1) * 8 + lastBits;
                } else {
                    *backLen = n * 8;
                }
                if (n == 0) {
                    n = 1;
                }
                if (n > 16) {
                    n = 16;
                }
                for (i = 0; i < n; i++) {
                    backData[i] = TM_MFRC522_ReadRegister(FIFODataReg);
                }
            }
        } else {
            status = MI_ERR;
        }
    }
    return status;
}

static TM_MFRC522_Status_t TM_MFRC522_Request(uint8_t reqMode, uint8_t* TagType) {
    TM_MFRC522_Status_t status;
    uint16_t backBits;

    TM_MFRC522_WriteRegister(BitFramingReg, 0x07);
    TagType[0] = reqMode;
    status = TM_MFRC522_ToCard(PCD_TRANSCEIVE, TagType, 1, TagType, &backBits);

    if ((status != MI_OK) || (backBits != 0x10)) {
        status = MI_ERR;
    }
    return status;
}

static TM_MFRC522_Status_t TM_MFRC522_Anticoll(uint8_t* serNum) {
    TM_MFRC522_Status_t status;
    uint8_t i;
    uint8_t serNumCheck = 0;
    uint16_t unLen;

    TM_MFRC522_WriteRegister(BitFramingReg, 0x00);
    serNum[0] = PICC_ANTICOLL;
    serNum[1] = 0x20;
    status = TM_MFRC522_ToCard(PCD_TRANSCEIVE, serNum, 2, serNum, &unLen);

    if (status == MI_OK) {
        for (i = 0; i < 4; i++) {
            serNumCheck ^= serNum[i];
        }
        if (serNumCheck != serNum[i]) {
            status = MI_ERR;
        }
    }
    return status;
}

TM_MFRC522_Status_t TM_MFRC522_Check(uint8_t* id) {
    TM_MFRC522_Status_t status;
    status = TM_MFRC522_Request(PICC_REQIDL, id);
    if (status == MI_OK) {
        status = TM_MFRC522_Anticoll(id);
    }
    TM_MFRC522_Halt();
    return status;
}

TM_MFRC522_Status_t TM_MFRC522_Compare(uint8_t* CardID, uint8_t* CompareID) {
    for (uint8_t i = 0; i < 5; i++) {
        if (CardID[i] != CompareID[i]) {
            return MI_ERR;
        }
    }
    return MI_OK;
}

void TM_MFRC522_Halt(void) {
    uint16_t unLen;
    uint8_t buff[4];

    buff[0] = PICC_HALT;
    buff[1] = 0;
    TM_MFRC522_ToCard(PCD_TRANSCEIVE, buff, 2, buff, &unLen);
}

