/* USER CODE BEGIN Header */
/* Chuong trinh diem danh RFID dung STM32F411 + FreeRTOS */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "rc522.h"
#include "ds3231.h"
#include "ssd1306.h"
#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_cdc.h"
#include "usbd_cdc_if.h"
#include <stdio.h>
#include <string.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef struct {
    char uid[15];
    uint8_t hours;
    uint8_t minutes;
    uint8_t seconds;
    uint8_t date;
    uint8_t month;
    uint16_t year;
    uint8_t mode_in_out; // 0: Vào (IN), 1: Ra (OUT)
    uint8_t mode_op;     // 0: Diem danh, 1: Dang ky the moi
} AttendanceEvent_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
I2C_HandleTypeDef hi2c1;

SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart1;

/* Definitions for defaultTask */
osThreadId_t defaultTaskHandle;
const osThreadAttr_t defaultTask_attributes = {
  .name = "defaultTask",
  .stack_size = 128 * 4,
  .priority = (osPriority_t) osPriorityNormal,
};
/* USER CODE BEGIN PV */
USBD_HandleTypeDef hUsbDeviceFS;
osMutexId_t i2cMutexHandle;
volatile uint8_t g_mode_in_out = 0;         // 0: Vao (IN), 1: Ra (OUT)
volatile uint8_t g_mode_op = 0;             // 0: Diem danh, 1: Dang ky the
volatile uint32_t g_last_activity_tick = 0; // Moc thoi gian bam nut / quet the gan nhat
volatile uint8_t g_is_sleeping = 0;         // Co bao man hinh cho tiet kiem dien
volatile uint32_t g_card_display_until = 0; // Giu thong bao quet the tren OLED trong 3s

DS3231_Time_t g_current_time;
volatile uint8_t g_pending_sync_flag = 0;
DS3231_Time_t g_pending_time;

// Chi luu danh sach ma the (UID) tren STM32, con ten SV de ben Google Sheet / Excel
#define MAX_CARDS 15
static char g_card_list[MAX_CARDS][9] = {
    "079CBF95",
    "3352072D",
    "13A4F20B",
    "8A34C115",
    "4F99A2D1"
};
static uint8_t g_num_cards = 5;

/* ==============================================================================
 * AT24C32 EEPROM DRIVER & OFFLINE STORAGE (Tich hop tren module DS3231)
 * I2C Address: 0x57 (8-bit: 0xAE write, 0xAF read)
 * Dung luong: 4096 Bytes (0x0000 -> 0x0FFF) - Luu tru vinh vien khong mat dien
 * ============================================================================== */
#define AT24C32_I2C_ADDR            (0x57 << 1)
#define EEPROM_MAGIC_0              0xAA
#define EEPROM_MAGIC_1              0x55

// Vung 1: Danh sach the (0x0000 - 0x00FF)
#define EEPROM_ADDR_MAGIC           0x0000
#define EEPROM_ADDR_NUM_CARDS       0x0002
#define EEPROM_ADDR_CARD_LIST       0x0004 // 15 the * 9 bytes = 135 bytes (0x0004 -> 0x008A)

// Vung 2: Diem danh offline (0x0100 - 0x0FFF)
#define EEPROM_ADDR_OFFLINE_META    0x0100
#define EEPROM_ADDR_OFFLINE_DATA    0x0120
#define MAX_EEPROM_OFFLINE          200

typedef struct __attribute__((packed)) {
    char uid[8];         // Ma the UID gom 8 ky tu
    uint8_t hours;
    uint8_t minutes;
    uint8_t seconds;
    uint8_t date;
    uint8_t month;
    uint8_t year_offset; // Nam - 2000 (vi du 2026 -> 26)
    uint8_t mode_in_out; // 0: VAO, 1: RA
    uint8_t mode_op;     // 0: DIEM DANH, 1: DANG KY
} EEPROM_Record_t;       // Kich thuoc 16 bytes de luu gon vao EEPROM

static uint16_t g_eeprom_offline_count = 0;
static uint16_t g_eeprom_offline_head = 0;
static uint16_t g_eeprom_offline_tail = 0;

static uint8_t g_eeprom_i2c_addr = AT24C32_I2C_ADDR;
static uint8_t g_eeprom_detected = 0;

static void EEPROM_ScanAddress(void) {
    g_eeprom_detected = 0;
    // Thu quet tu 0x57 xuong 0x50 de tu dong nhan dien chip AT24C32 tren module DS3231
    for (uint8_t a = 0x57; ; a--) {
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(a << 1), 2, 20) == HAL_OK) {
            g_eeprom_i2c_addr = (uint8_t)(a << 1);
            g_eeprom_detected = 1;
            break;
        }
        if (a == 0x50) break;
    }
}

static void EEPROM_Delay(uint32_t ms) {
    if (osKernelGetState() == osKernelRunning) {
        osDelay(ms);
    } else {
        HAL_Delay(ms);
    }
}

static HAL_StatusTypeDef EEPROM_WriteRaw(uint16_t mem_addr, const uint8_t *data, uint16_t size) {
    if (!g_eeprom_detected) return HAL_ERROR;
    uint16_t written = 0;
    while (written < size) {
        uint16_t page_offset = (mem_addr + written) % 32;
        uint16_t chunk = 32 - page_offset;
        if (chunk > (size - written)) {
            chunk = size - written;
        }

        HAL_StatusTypeDef status = HAL_I2C_Mem_Write(&hi2c1, g_eeprom_i2c_addr, 
                                                     mem_addr + written, 
                                                     I2C_MEMADD_SIZE_16BIT, 
                                                     (uint8_t*)(data + written), 
                                                     chunk, 100);
        if (status != HAL_OK) return status;
        written += chunk;
        EEPROM_Delay(6); // AT24C32 can toi da 5ms de ghi xong
    }
    return HAL_OK;
}

static HAL_StatusTypeDef EEPROM_ReadRaw(uint16_t mem_addr, uint8_t *data, uint16_t size) {
    if (!g_eeprom_detected) return HAL_ERROR;
    return HAL_I2C_Mem_Read(&hi2c1, g_eeprom_i2c_addr, mem_addr, I2C_MEMADD_SIZE_16BIT, data, size, 100);
}

static HAL_StatusTypeDef EEPROM_WriteSafe(uint16_t mem_addr, const uint8_t *data, uint16_t size) {
    HAL_StatusTypeDef status;
    uint8_t has_mutex = 0;
    if (osKernelGetState() == osKernelRunning && i2cMutexHandle != NULL) {
        if (osMutexAcquire(i2cMutexHandle, 300) == osOK) {
            has_mutex = 1;
        } else {
            return HAL_BUSY;
        }
    }
    status = EEPROM_WriteRaw(mem_addr, data, size);
    if (has_mutex) {
        osMutexRelease(i2cMutexHandle);
    }
    return status;
}

static HAL_StatusTypeDef EEPROM_ReadSafe(uint16_t mem_addr, uint8_t *data, uint16_t size) {
    HAL_StatusTypeDef status;
    uint8_t has_mutex = 0;
    if (osKernelGetState() == osKernelRunning && i2cMutexHandle != NULL) {
        if (osMutexAcquire(i2cMutexHandle, 300) == osOK) {
            has_mutex = 1;
        } else {
            return HAL_BUSY;
        }
    }
    status = EEPROM_ReadRaw(mem_addr, data, size);
    if (has_mutex) {
        osMutexRelease(i2cMutexHandle);
    }
    return status;
}

void EEPROM_LuuDanhSachThe(void) {
    EEPROM_WriteSafe(EEPROM_ADDR_NUM_CARDS, &g_num_cards, 1);
    if (g_num_cards > 0) {
        EEPROM_WriteSafe(EEPROM_ADDR_CARD_LIST, (const uint8_t*)g_card_list, g_num_cards * 9);
    }
}

void EEPROM_LuuOfflineMeta(void) {
    uint16_t meta[3] = {g_eeprom_offline_count, g_eeprom_offline_head, g_eeprom_offline_tail};
    EEPROM_WriteSafe(EEPROM_ADDR_OFFLINE_META, (const uint8_t*)meta, sizeof(meta));
}

void EEPROM_InitSystem(void) {
    EEPROM_ScanAddress();
    uint8_t magic[2] = {0};
    if (EEPROM_ReadSafe(EEPROM_ADDR_MAGIC, magic, 2) == HAL_OK && 
        magic[0] == EEPROM_MAGIC_0 && magic[1] == EEPROM_MAGIC_1) {
        // EEPROM da co du lieu: Nap danh sach the va ban ghi diem danh luu tam
        uint8_t num = 0;
        EEPROM_ReadSafe(EEPROM_ADDR_NUM_CARDS, &num, 1);
        if (num <= MAX_CARDS) {
            g_num_cards = num;
            if (g_num_cards > 0) {
                EEPROM_ReadSafe(EEPROM_ADDR_CARD_LIST, (uint8_t*)g_card_list, g_num_cards * 9);
            }
        }

        // Doc thong tin so luong ban ghi diem danh luu tam
        uint16_t meta[3];
        if (EEPROM_ReadSafe(EEPROM_ADDR_OFFLINE_META, (uint8_t*)meta, sizeof(meta)) == HAL_OK) {
            g_eeprom_offline_count = (meta[0] <= MAX_EEPROM_OFFLINE) ? meta[0] : 0;
            g_eeprom_offline_head = (meta[1] < MAX_EEPROM_OFFLINE) ? meta[1] : 0;
            g_eeprom_offline_tail = (meta[2] < MAX_EEPROM_OFFLINE) ? meta[2] : 0;
        }
    } else {
        // Khoi tao EEPROM lan dau tien khi chua co du lieu
        magic[0] = EEPROM_MAGIC_0;
        magic[1] = EEPROM_MAGIC_1;
        EEPROM_WriteSafe(EEPROM_ADDR_MAGIC, magic, 2);

        // Luu 5 the mac dinh ban dau vao EEPROM
        EEPROM_WriteSafe(EEPROM_ADDR_NUM_CARDS, &g_num_cards, 1);
        EEPROM_WriteSafe(EEPROM_ADDR_CARD_LIST, (const uint8_t*)g_card_list, g_num_cards * 9);

        // Dat so luong ban ghi luu tam ban dau ve 0
        uint16_t meta[3] = {0, 0, 0};
        EEPROM_WriteSafe(EEPROM_ADDR_OFFLINE_META, (const uint8_t*)meta, sizeof(meta));
        g_eeprom_offline_count = 0;
        g_eeprom_offline_head = 0;
        g_eeprom_offline_tail = 0;
    }
}

void EEPROM_LuuBanGhiOffline(const AttendanceEvent_t* ev) {
    EEPROM_Record_t rec;
    memset(&rec, 0, sizeof(rec));
    strncpy(rec.uid, ev->uid, 8);
    rec.hours = ev->hours;
    rec.minutes = ev->minutes;
    rec.seconds = ev->seconds;
    rec.date = ev->date;
    rec.month = ev->month;
    rec.year_offset = (ev->year >= 2000) ? (uint8_t)(ev->year - 2000) : 0;
    rec.mode_in_out = ev->mode_in_out;
    rec.mode_op = ev->mode_op;

    uint16_t slot_addr = EEPROM_ADDR_OFFLINE_DATA + (g_eeprom_offline_head * sizeof(EEPROM_Record_t));
    if (EEPROM_WriteSafe(slot_addr, (const uint8_t*)&rec, sizeof(EEPROM_Record_t)) == HAL_OK) {
        g_eeprom_offline_head = (g_eeprom_offline_head + 1) % MAX_EEPROM_OFFLINE;
        if (g_eeprom_offline_count < MAX_EEPROM_OFFLINE) {
            g_eeprom_offline_count++;
        } else {
            // Neu day bo nho: ghi de len ban ghi cu nhat
            g_eeprom_offline_tail = (g_eeprom_offline_tail + 1) % MAX_EEPROM_OFFLINE;
        }
        EEPROM_LuuOfflineMeta();
    }
}

HAL_StatusTypeDef EEPROM_DocBanGhiOffline(uint16_t slot_idx, EEPROM_Record_t* out_rec) {
    uint16_t slot_addr = EEPROM_ADDR_OFFLINE_DATA + (slot_idx * sizeof(EEPROM_Record_t));
    return EEPROM_ReadSafe(slot_addr, (uint8_t*)out_rec, sizeof(EEPROM_Record_t));
}

int TimTheTrongDS(const char* uid) {
    for (int i = 0; i < g_num_cards; i++) {
        if (strcmp(g_card_list[i], uid) == 0) {
            return i;
        }
    }
    return -1;
}

int ThemTheMoi(const char* uid) {
    int idx = TimTheTrongDS(uid);
    if (idx >= 0) return idx;
    if (g_num_cards < MAX_CARDS) {
        strncpy(g_card_list[g_num_cards], uid, 8);
        g_card_list[g_num_cards][8] = '\0';
        g_num_cards++;
        // Luu the moi vao EEPROM de khong bi mat khi tat nguon
        EEPROM_LuuDanhSachThe();
        return g_num_cards - 1;
    }
    return -1;
}

void XoaToanBoThe(void) {
    memset(g_card_list, 0, sizeof(g_card_list));
    g_num_cards = 0;
    // Cap nhat vao EEPROM de xoa sach the khoi bo nho
    EEPROM_LuuDanhSachThe();
}

/* FreeRTOS Handles */
osThreadId_t rfidTaskHandle;
osThreadId_t displayTaskHandle;
osThreadId_t serialTaskHandle;
osThreadId_t powerTaskHandle;

osMessageQueueId_t cardQueueHandle;

const osThreadAttr_t rfidTask_attributes = {
    .name = "rfidTask",
    .stack_size = 256 * 4,
    .priority = (osPriority_t) osPriorityAboveNormal,
};

const osThreadAttr_t displayTask_attributes = {
    .name = "displayTask",
    .stack_size = 512 * 4,
    .priority = (osPriority_t) osPriorityNormal,
};

const osThreadAttr_t serialTask_attributes = {
    .name = "serialTask",
    .stack_size = 512 * 4,
    .priority = (osPriority_t) osPriorityNormal,
};

const osThreadAttr_t powerTask_attributes = {
    .name = "powerTask",
    .stack_size = 128 * 4,
    .priority = (osPriority_t) osPriorityLow,
};
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_I2C1_Init(void);
static void MX_SPI1_Init(void);
static void MX_USART1_UART_Init(void);
void StartDefaultTask(void *argument);

/* USER CODE BEGIN PFP */
void Buzzer_Beep(uint16_t duration_ms, uint8_t times);
void OLED_PrintCenter(uint8_t y, const char* str);
void StartRfidTask(void *argument);
void StartDisplayRtcTask(void *argument);
void StartSerialCommTask(void *argument);
void StartPowerManagerTask(void *argument);
uint8_t IsHostListening(void);

#ifdef __GNUC__
int __io_putchar(int ch) {
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 10);
    return ch;
}
int _write(int file, char *ptr, int len) {
    HAL_UART_Transmit(&huart1, (uint8_t *)ptr, len, 100);
    return len;
}
#else
int fputc(int ch, FILE *f) {
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 10);
    return ch;
}
#endif
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_I2C1_Init();
  MX_SPI1_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  // Nhay den PC13 bao hieu mach bat nguon
  for (int i = 0; i < 6; i++) {
      HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
      HAL_Delay(80);
  }

  // Bat OLED va hien man hinh chao khoi dong
  ssd1306_Init(&hi2c1);
  ssd1306_Fill(SSD1306_COLOR_BLACK);
  OLED_PrintCenter(27, "Dang khoi dong...");
  ssd1306_UpdateScreen();

  // Khoi tao dong ho DS3231 va dau doc the RC522
  DS3231_Init(&hi2c1);
  EEPROM_InitSystem();
  TM_MFRC522_Init(&hspi1);

  // Chi dat gio ban dau neu DS3231 chua cai gio (nam <= 2000)
  DS3231_Time_t chk_time;
  if (DS3231_GetTime(&chk_time) != HAL_OK || chk_time.year <= 2000 || chk_time.year > 2090) {
      DS3231_SetFromCompilerTime();
  }

  // Coi keu 1 tieng bao da khoi dong xong (dung HAL_Delay truoc khi khoi dong FreeRTOS)
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
  HAL_Delay(80);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
  HAL_Delay(300);

  printf("He thong diem danh RFID san sang.\r\n");

  // Khoi tao cong USB Type-C lam cong COM ao gui du lieu vao Excel
  USBD_Init(&hUsbDeviceFS, &FS_Desc, DEVICE_FS);
  USBD_RegisterClass(&hUsbDeviceFS, &USBD_CDC);
  USBD_CDC_RegisterInterface(&hUsbDeviceFS, &USBD_Interface_fops_FS);
  USBD_Start(&hUsbDeviceFS);
  USBD_CDC_ReceivePacket(&hUsbDeviceFS);
  /* USER CODE END 2 */

  /* Init scheduler */
  osKernelInitialize();

  /* USER CODE BEGIN RTOS_MUTEX */
  // Mutex tranh dung do khi OLED va DS3231 dung chung I2C1
  i2cMutexHandle = osMutexNew(NULL);
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  // Hang doi truyen du lieu the sang task gui USB / Excel
  cardQueueHandle = osMessageQueueNew(8, sizeof(AttendanceEvent_t), NULL);
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* creation of defaultTask */
  defaultTaskHandle = osThreadNew(StartDefaultTask, NULL, &defaultTask_attributes);

  /* USER CODE BEGIN RTOS_THREADS */
  rfidTaskHandle    = osThreadNew(StartRfidTask, NULL, &rfidTask_attributes);
  displayTaskHandle = osThreadNew(StartDisplayRtcTask, NULL, &displayTask_attributes);
  serialTaskHandle  = osThreadNew(StartSerialCommTask, NULL, &serialTask_attributes);
  powerTaskHandle   = osThreadNew(StartPowerManagerTask, NULL, &powerTask_attributes);

  g_last_activity_tick = osKernelGetTickCount();
  /* USER CODE END RTOS_THREADS */

  /* USER CODE BEGIN RTOS_EVENTS */
  /* add events, ... */
  /* USER CODE END RTOS_EVENTS */

  /* Start scheduler */
  osKernelStart();

  /* We should never get here as control is now taken by the scheduler */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 192;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief SPI1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_SPI1_Init(void)
{

  /* USER CODE BEGIN SPI1_Init 0 */

  /* USER CODE END SPI1_Init 0 */

  /* USER CODE BEGIN SPI1_Init 1 */

  /* USER CODE END SPI1_Init 1 */
  /* SPI1 parameter configuration*/
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  hspi1.Init.CRCPolynomial = 10;
  if (HAL_SPI_Init(&hspi1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN SPI1_Init 2 */

  /* USER CODE END SPI1_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LED_ONBOARD_GPIO_Port, LED_ONBOARD_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, BUZZER_Pin|RC522_CS_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(RC522_RST_GPIO_Port, RC522_RST_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : LED_ONBOARD_Pin */
  GPIO_InitStruct.Pin = LED_ONBOARD_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_ONBOARD_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : BTN_POWER_WAKEUP_Pin */
  GPIO_InitStruct.Pin = BTN_POWER_WAKEUP_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(BTN_POWER_WAKEUP_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : BUZZER_Pin RC522_CS_Pin */
  GPIO_InitStruct.Pin = BUZZER_Pin|RC522_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : RC522_RST_Pin */
  GPIO_InitStruct.Pin = RC522_RST_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(RC522_RST_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : BTN_IN_OUT_Pin BTN_MODE_REGISTER_Pin */
  GPIO_InitStruct.Pin = BTN_IN_OUT_Pin|BTN_MODE_REGISTER_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
// Ham keu coi buzzer (an toan ca truoc va sau khi FreeRTOS khoi dong)
void Buzzer_Beep(uint16_t duration_ms, uint8_t times) {
    for (uint8_t i = 0; i < times; i++) {
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_SET);
        if (osKernelGetState() == osKernelRunning) {
            osDelay(duration_ms);
        } else {
            HAL_Delay(duration_ms);
        }
        HAL_GPIO_WritePin(GPIOA, GPIO_PIN_1, GPIO_PIN_RESET);
        if (times > 1) {
            if (osKernelGetState() == osKernelRunning) {
                osDelay(80);
            } else {
                HAL_Delay(80);
            }
        }
    }
}

// Ham in chu can giua man hinh OLED 128x64 (Font 7x10)
void OLED_PrintCenter(uint8_t y, const char* str) {
    int len = (int)strlen(str);
    int x = (128 - (len * 7)) / 2;
    if (x < 0) x = 0;
    ssd1306_SetCursor((uint8_t)x, y);
    ssd1306_WriteString((char*)str, Font_7x10, SSD1306_COLOR_WHITE);
}

// Task doc the RFID
void StartRfidTask(void *argument) {
    uint8_t card_uid[5];
    uint8_t last_uid[5] = {0};
    uint32_t last_scan_tick = 0;
    AttendanceEvent_t event;

    for (;;) {
        if (TM_MFRC522_Check(card_uid) == MI_OK) {
            uint32_t current_tick = osKernelGetTickCount();

            // Khong doc trung cung 1 the lien tuc trong 3s
            if (memcmp(card_uid, last_uid, 5) != 0 || (current_tick - last_scan_tick > 3000)) {
                memcpy(last_uid, card_uid, 5);
                last_scan_tick = current_tick;
                g_last_activity_tick = current_tick;
                g_is_sleeping = 0;

                // Doc ngay gio tu DS3231
                DS3231_Time_t t;
                if (osMutexAcquire(i2cMutexHandle, 200) == osOK) {
                    DS3231_GetTime(&t);
                    osMutexRelease(i2cMutexHandle);
                } else {
                    t = g_current_time;
                }

                // Chuyen ma the sang chuoi Hex
                sprintf(event.uid, "%02X%02X%02X%02X", card_uid[0], card_uid[1], card_uid[2], card_uid[3]);
                event.hours = t.hours;
                event.minutes = t.minutes;
                event.seconds = t.seconds;
                event.date = t.date;
                event.month = t.month;
                event.year = t.year;
                event.mode_in_out = g_mode_in_out;
                event.mode_op = g_mode_op;

                // Giu man hinh ket qua quet trong 3s roi moi ve man hinh chinh
                g_card_display_until = current_tick + 3000;

                if (g_mode_op == 1) {
                    // Che do dang ky the moi: Luu the vao he thong va gui goi tin DANG KY len Excel
                    ThemTheMoi(event.uid);
                    Buzzer_Beep(80, 2);
                    osMessageQueuePut(cardQueueHandle, &event, 0U, 100);

                    if (osMutexAcquire(i2cMutexHandle, 300) == osOK) {
                        ssd1306_Fill(SSD1306_COLOR_BLACK);
                        OLED_PrintCenter(16, "DK THANH CONG");

                        char oled_uid[25];
                        sprintf(oled_uid, "UID: %s", event.uid);
                        OLED_PrintCenter(36, oled_uid);

                        ssd1306_UpdateScreen();
                        osMutexRelease(i2cMutexHandle);
                    }

                    osDelay(3000);
                } else {
                    // Che do diem danh (Vao / Ra)
                    int card_idx = TimTheTrongDS(event.uid);

                    if (card_idx >= 0) {
                        // The hop le
                        Buzzer_Beep(80, 1);
                        osMessageQueuePut(cardQueueHandle, &event, 0U, 100);

                        if (osMutexAcquire(i2cMutexHandle, 300) == osOK) {
                            ssd1306_Fill(SSD1306_COLOR_BLACK);
                            OLED_PrintCenter(10, "DIEM DANH HOP LE");

                            char oled_uid[25];
                            sprintf(oled_uid, "UID: %s", event.uid);
                            OLED_PrintCenter(26, oled_uid);

                            if (!IsHostListening()) {
                                char oled_off[25];
                                sprintf(oled_off, "DA LUU (OFFLINE: %d)", (int)(g_eeprom_offline_count + 1));
                                OLED_PrintCenter(42, oled_off);
                            } else {
                                OLED_PrintCenter(42, (event.mode_in_out == 0) ? "TRANG THAI: VAO" : "TRANG THAI: RA");
                            }

                            ssd1306_UpdateScreen();
                            osMutexRelease(i2cMutexHandle);
                        }

                        osDelay(3000);
                    } else {
                        // The chua dang ky hoac the da bi xoa sach khoi bo nho
                        Buzzer_Beep(120, 3);

                        if (osMutexAcquire(i2cMutexHandle, 300) == osOK) {
                            ssd1306_Fill(SSD1306_COLOR_BLACK);
                            OLED_PrintCenter(16, "THE CHUA DANG KY");

                            char oled_uid[25];
                            sprintf(oled_uid, "UID: %s", event.uid);
                            OLED_PrintCenter(36, oled_uid);

                            ssd1306_UpdateScreen();
                            osMutexRelease(i2cMutexHandle);
                        }

                        osDelay(3000);
                    }
                }
            }
        } else {
            if ((osKernelGetTickCount() - last_scan_tick) > 2000) {
                memset(last_uid, 0, sizeof(last_uid));
            }
        }

        osDelay(60);
    }
}

// Task doc nut bam (PB1, PB10, PA0) va cap nhat gio len man hinh OLED
void StartDisplayRtcTask(void *argument) {
    DS3231_Time_t t;
    char str_time[25];
    char str_date[25];
    char str_mode[25];
    uint32_t last_display_tick = 0;

    // Doc trang thai ban dau cua nut de tranh kich hoat nham khi moi bat nguon
    uint8_t btn1_last = HAL_GPIO_ReadPin(GPIOB, BTN_IN_OUT_Pin);
    uint8_t btn2_last = HAL_GPIO_ReadPin(GPIOB, BTN_MODE_REGISTER_Pin);
    uint8_t btn0_last = HAL_GPIO_ReadPin(GPIOA, BTN_POWER_WAKEUP_Pin);
    uint8_t need_refresh = 1;

    for (;;) {
        uint32_t now = osKernelGetTickCount();

        // Nut PB1: chon Vao hay Ra
        uint8_t btn1_now = HAL_GPIO_ReadPin(GPIOB, BTN_IN_OUT_Pin);
        if (btn1_last == GPIO_PIN_SET && btn1_now == GPIO_PIN_RESET) {
            osDelay(25); // cho 25ms chong doi nut
            if (HAL_GPIO_ReadPin(GPIOB, BTN_IN_OUT_Pin) == GPIO_PIN_RESET) {
                g_mode_in_out = !g_mode_in_out;
                g_last_activity_tick = now;
                g_is_sleeping = 0;
                Buzzer_Beep(60, 1);
                need_refresh = 1;
            }
        }
        btn1_last = btn1_now;

        // Nut PB10: Chuyen doi che do DIEM DANH (0) <-> DANG KY (1)
        uint8_t btn2_now = HAL_GPIO_ReadPin(GPIOB, BTN_MODE_REGISTER_Pin);
        if (btn2_last == GPIO_PIN_SET && btn2_now == GPIO_PIN_RESET) {
            osDelay(25); // Cho 25ms chong doi nut
            if (HAL_GPIO_ReadPin(GPIOB, BTN_MODE_REGISTER_Pin) == GPIO_PIN_RESET) {
                g_mode_op = (g_mode_op == 1) ? 0 : 1;
                g_last_activity_tick = now;
                g_is_sleeping = 0;
                Buzzer_Beep(60, 1);
                need_refresh = 1;
            }
        }
        btn2_last = btn2_now;

        // Nut KEY (PA0 onboard): Nhiem vu duy nhat la XOA TOAN BO THE trong bo nho STM32
        uint8_t btn0_now = HAL_GPIO_ReadPin(GPIOA, BTN_POWER_WAKEUP_Pin);
        if (btn0_last == GPIO_PIN_SET && btn0_now == GPIO_PIN_RESET) {
            osDelay(30); // Cho 30ms chong doi nut
            if (HAL_GPIO_ReadPin(GPIOA, BTN_POWER_WAKEUP_Pin) == GPIO_PIN_RESET) {
                XoaToanBoThe();
                g_last_activity_tick = now;
                g_is_sleeping = 0;
                Buzzer_Beep(120, 2); // 2 tieng bip dai bao da xoa sach the
                if (osMutexAcquire(i2cMutexHandle, 300) == osOK) {
                    ssd1306_Fill(SSD1306_COLOR_BLACK);
                    OLED_PrintCenter(20, "DA XOA");
                    OLED_PrintCenter(36, "HET THE!");
                    ssd1306_UpdateScreen();
                    osMutexRelease(i2cMutexHandle);
                }
                g_card_display_until = now + 2500; // Giu thong bao 2.5s roi tu ve dong ho
                need_refresh = 1;
            }
        }
        btn0_last = btn0_now;

        // Neu co lenh dong bo gio tu PC gui qua USB Type-C: Cap nhat an toan tranh dung I2C
        if (g_pending_sync_flag) {
            if (osMutexAcquire(i2cMutexHandle, 200) == osOK) {
                DS3231_SetTime(&g_pending_time);
                g_current_time = g_pending_time;
                osMutexRelease(i2cMutexHandle);
            }
            g_pending_sync_flag = 0;
            g_last_activity_tick = now;
            g_is_sleeping = 0;
            need_refresh = 1;
            Buzzer_Beep(60, 2); // Bao hieu dong bo thanh cong bang 2 tieng bip
        }

        // Cap nhat dong ho moi 1s hoac ngay khi bam nut (khong de len luc dang hien ket qua quet the)
        if (now >= g_card_display_until && !g_is_sleeping && (need_refresh || (now - last_display_tick >= 1000))) {
            need_refresh = 0;
            last_display_tick = now;

            if (osMutexAcquire(i2cMutexHandle, 200) == osOK) {
                DS3231_GetTime(&t);
                g_current_time = t;

                ssd1306_Fill(SSD1306_COLOR_BLACK);

                OLED_PrintCenter(2, "DIEM DANH SV");

                sprintf(str_time, "%02d:%02d:%02d", t.hours, t.minutes, t.seconds);
                OLED_PrintCenter(18, str_time);

                sprintf(str_date, "%02d/%02d/%04d", t.date, t.month, t.year);
                OLED_PrintCenter(32, str_date);

                if (g_mode_op == 0) {
                    if (g_eeprom_offline_count > 0 && IsHostListening()) {
                        sprintf(str_mode, "DL OFFLINE: %d", (int)g_eeprom_offline_count);
                    } else {
                        sprintf(str_mode, "CHE DO: %s", (g_mode_in_out == 0) ? "VAO" : "RA");
                    }
                } else {
                    sprintf(str_mode, "CHE DO: DANG KY");
                }
                OLED_PrintCenter(48, str_mode);

                ssd1306_UpdateScreen();
                osMutexRelease(i2cMutexHandle);
            }
        }

        osDelay(40);
    }
}

// Kiem tra xem co dang ket noi voi may tinh qua cong USB hay khong
uint8_t IsHostListening(void) {
    if (hUsbDeviceFS.dev_state != USBD_STATE_CONFIGURED) {
        return 0; // Chua ket noi may tinh (dung cu sac / pin du phong) -> Che do Offline
    }
    return 1; // Da ket noi voi may tinh -> Che do Online
}

// Gui chuoi du lieu qua cong USB Type-C cho Excel
static uint8_t GuiQuaUSB(const char* text, uint16_t len) {
    if (!IsHostListening()) {
        return USBD_FAIL; // Khong co ket noi may tinh: tra ve loi de luu vao EEPROM
    }
    USBD_CDC_HandleTypeDef *hcdc = (USBD_CDC_HandleTypeDef*)hUsbDeviceFS.pClassData;
    for (int i = 0; i < 25; i++) {
        uint8_t res = CDC_Transmit_FS((uint8_t*)text, len);
        if (res == USBD_OK) {
            return USBD_OK;
        }
        if (res != USBD_BUSY) {
            return res;
        }
        osDelay(2);
    }
    // Giai phong bo dem neu gap su co truyen de khong bi treo
    if (hcdc != NULL && hcdc->TxState != 0U) {
        hcdc->TxState = 0U;
    }
    return USBD_BUSY;
}

// Doc lenh chinh gio tu may tinh gui xuong (SYNC:YYYY,MM,DD,HH,MM,SS)
static void XuLyLenhChinhGio(char c, char* rx_line, uint8_t* rx_idx, uint8_t max_len) {
    if (c == '\n' || c == '\r') {
        if (*rx_idx > 0) {
            rx_line[*rx_idx] = '\0';

            char* sync_ptr = strstr(rx_line, "SYNC:");
            if (sync_ptr != NULL) {
                int y, m, d, h, min, s;
                if (sscanf(sync_ptr, "SYNC:%d,%d,%d,%d,%d,%d", &y, &m, &d, &h, &min, &s) == 6) {
                    g_pending_time.year = (uint16_t)y;
                    g_pending_time.month = (uint8_t)m;
                    g_pending_time.date = (uint8_t)d;
                    g_pending_time.hours = (uint8_t)h;
                    g_pending_time.minutes = (uint8_t)min;
                    g_pending_time.seconds = (uint8_t)s;
                    g_pending_time.dayOfWeek = 1;
                    g_pending_sync_flag = 1; // Bat co de task man hinh cap nhat gio moi vao DS3231

                    char ack[64];
                    int len = sprintf(ack, "SYNC_OK,%02d:%02d:%02d,%02d/%02d/%04d\r\n", h, min, s, d, m, y);
                    GuiQuaUSB(ack, (uint16_t)len);
                    printf("%s", ack);
                }
            }
            *rx_idx = 0;
        }
    } else if (*rx_idx < max_len - 1) {
        rx_line[(*rx_idx)++] = c;
    }
}

// Task gui du lieu quet the dang CSV qua USB Type-C vao Excel Data Streamer
void StartSerialCommTask(void *argument) {
    AttendanceEvent_t event;
    static char rx_line[64];
    static uint8_t rx_idx = 0;

    for (;;) {
        // 1. Khi quet the luc dang Online: Uu tien xa toan bo ban ghi offline cu truoc roi moi gui the moi
        uint8_t has_event = (osMessageQueueGet(cardQueueHandle, &event, NULL, 40) == osOK);
        if (has_event && IsHostListening()) {
            while (g_eeprom_offline_count > 0) {
                EEPROM_Record_t rec;
                if (EEPROM_DocBanGhiOffline(g_eeprom_offline_tail, &rec) == HAL_OK) {
                    char csv_buf[96];
                    int off_len = sprintf(csv_buf, "%.8s,%02d:%02d:%02d,%02d/%02d/%04d,%s,%s\r\n",
                                          rec.uid,
                                          rec.hours, rec.minutes, rec.seconds,
                                          rec.date, rec.month, (int)rec.year_offset + 2000,
                                          (rec.mode_in_out == 0) ? "VAO" : "RA",
                                          (rec.mode_op == 0) ? "DIEM DANH" : "DANG KY");
                    if (GuiQuaUSB(csv_buf, (uint16_t)off_len) == USBD_OK) {
                        printf("[EEPROM FLUSH] %s", csv_buf);
                        g_eeprom_offline_tail = (g_eeprom_offline_tail + 1) % MAX_EEPROM_OFFLINE;
                        g_eeprom_offline_count--;
                        EEPROM_LuuOfflineMeta();
                        osDelay(35); // Giu nhip 35ms de Excel Data Streamer kip ghi nhan tung dong
                    } else {
                        break; // Gap loi truyen thi dung lai giu nguyen ban ghi
                    }
                } else {
                    break;
                }
            }
        }

        // 2. Gui du lieu the vua quet len Excel
        if (has_event) {
            char csv_line[96];
            int len = sprintf(csv_line, "%s,%02d:%02d:%02d,%02d/%02d/%04d,%s,%s\r\n",
                              event.uid,
                              event.hours, event.minutes, event.seconds,
                              event.date, event.month, event.year,
                              (event.mode_in_out == 0) ? "VAO" : "RA",
                              (event.mode_op == 0) ? "DIEM DANH" : "DANG KY");
            if (GuiQuaUSB(csv_line, (uint16_t)len) != USBD_OK) {
                // Neu khong gui duoc qua USB: Luu tam vao EEPROM
                EEPROM_LuuBanGhiOffline(&event);
            }
            printf("%s", csv_line);
        }

        // 3. Nhan lenh chinh gio tu may tinh qua USB Type-C
        uint8_t usb_ch;
        while (CDC_ReadByte(&usb_ch)) {
            XuLyLenhChinhGio((char)usb_ch, rx_line, &rx_idx, sizeof(rx_line));
        }

        // 4. Nhan lenh chinh gio qua UART1 (du phong)
        while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_RXNE)) {
            char c = (char)(huart1.Instance->DR & 0xFF);
            XuLyLenhChinhGio(c, rx_line, &rx_idx, sizeof(rx_line));
        }
    }
}

// Task man hinh cho khi khong bam nut hoac quet the qua 60s
void StartPowerManagerTask(void *argument) {
    for (;;) {
        uint32_t now = osKernelGetTickCount();

        if (!g_is_sleeping && (now - g_last_activity_tick) >= 60000) {
            g_is_sleeping = 1;

            if (osMutexAcquire(i2cMutexHandle, 200) == osOK) {
                ssd1306_Fill(SSD1306_COLOR_BLACK);
                OLED_PrintCenter(18, "TIET KIEM DIEN");
                OLED_PrintCenter(38, "BAM NUT / QUET THE");
                ssd1306_UpdateScreen();
                osMutexRelease(i2cMutexHandle);
            }
        }

        osDelay(1000);
    }
}
/* USER CODE END 4 */

/* USER CODE BEGIN Header_StartDefaultTask */
/**
  * @brief  Function implementing the defaultTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_StartDefaultTask */
void StartDefaultTask(void *argument)
{
  /* USER CODE BEGIN 5 */
  /* Infinite loop */
  for(;;)
  {
    osDelay(1000);
  }
  /* USER CODE END 5 */
}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM4 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM4)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
