/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32h7xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */
void Boot_Diagnostic_SetStage(uint8_t stage);
void Boot_Diagnostic_CpuFault(void);
void Boot_Diagnostic_Assert(void);
void Boot_Diagnostic_Tick(void);

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
/* USER CODE BEGIN Private defines */
#include "board_pins.h"
#include "board_v2.h"
#define RS485_DIR_Pin BOARD_RS485_DIR_Pin
#define RS485_DIR_GPIO_Port BOARD_RS485_DIR_GPIO_Port
/* Set to 0 only on a board with a working 25 MHz crystal. */
#ifndef BOARD_V2_INTERNAL_CLOCK
#define BOARD_V2_INTERNAL_CLOCK 1U
#endif
#define BOARD_LED_ON GPIO_PIN_SET
#define BOARD_LED_OFF GPIO_PIN_RESET

/* Verified RS485 direction polarity: high transmits, low receives. */
#define RS485_DIR_TX GPIO_PIN_SET
#define RS485_DIR_RX GPIO_PIN_RESET

/*
 * Optional RS485 communication diagnostic LED (PC13).
 *  - OFF   : no valid RS485 frame received within the watchdog window.
 *  - ON    : the last received frame passed Modbus validation.
 *  - BLINK : the last received frame failed validation (CRC/address/length).
 * The formal firmware reserves PC13 for the system heartbeat, so this must stay
 * disabled. RS485 frame counters remain available through registers 0x0060-0x0063.
 */
#define RS485_COMM_LED_DIAGNOSTIC 0U

/*
 * 固件版本号（联合控制器平台化移植 V1.0.0 起）。
 * 每次修改固件后递增，串口启动日志打印以便上位机确认烧录版本。
 */
#define APP_FIRMWARE_VERSION   BOARD_FW_VERSION

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
