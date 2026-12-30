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
/**
 * @brief 固件版本号（联合控制器联调固件）。
 * @note  每次修改固件源码后必须递增修订号，编译烧录后通过调试口启动日志
 *        （"Project start ok! FW=..."）确认实际运行版本，便于区分新旧固件。
 */
#define APP_FIRMWARE_VERSION   "V1.5.8"

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define RS485_DE_RE_Pin GPIO_PIN_15
#define RS485_DE_RE_GPIO_Port GPIOE

/* USER CODE BEGIN Private defines */
#define APP_RS485_DEBUG_ONLY 0U

/* Standalone AD7606 minimal SPI link test: USART2 debug + AD7606 only. */
#define APP_AD7606_DIAGNOSTIC_ONLY 1U

/* Standalone MAX31865/PT100 SPI communication test. */
#define APP_MAX31865_DIAGNOSTIC_ONLY 0U

/* Standalone W25Q128 QSPI communication test. */
#define APP_W25Q128_DIAGNOSTIC_ONLY 0U

/* Standalone PA4 current output and PA5 voltage output DAC test. */
#define APP_ANALOG_OUTPUT_DIAGNOSTIC_ONLY 0U

/* Standalone eight-channel isolated digital-input test. */
#define APP_DIGITAL_INPUT_DIAGNOSTIC_ONLY 0U

/* Standalone CAN1 physical-bus test with USART2 diagnostics. */
#define APP_CAN_DIAGNOSTIC_ONLY 0U

/* Standalone W5500 Ethernet TCP echo test. */
#define APP_ETHERNET_DIAGNOSTIC_ONLY 0U

/* Temporary TX-only test. Set both test switches to 0 to restore Modbus. */
#define APP_RS485_TX_LOG_ONLY 0U

/* Temporary RX-only LED test. Any received frame turns PA0 on. */
#define APP_RS485_RX_LED_ONLY 0U

/* Minimal Modbus test: run only USART1, debug USART2 and the Modbus task. */
#define APP_RS485_MINIMAL_MODBUS_ONLY 0U

/* 联合控制器（IO 逻辑字节码虚拟机）联调测试：完整初始化数字 IO/RS485/存储，
   启动 Modbus + IO 逻辑 + 数字 IO 采集任务，配合上位机 DSL 编译镜像验证。 */
#define APP_IO_LOGIC_VM_ONLY 0U

/* Return deterministic, time-varying acquisition data through Modbus. */
#define MODBUS_REGISTER_TEST_MODE 1U

/* PA0 communication diagnostic: off=no frame, on=valid frame, blink=bad frame. */
#define RS485_COMM_LED_DIAGNOSTIC 1U

#define PA0_LED_Pin GPIO_PIN_0
#define PA0_LED_GPIO_Port GPIOA

#define RS485_DIR_Pin GPIO_PIN_12
#define RS485_DIR_GPIO_Port GPIOA

/* LED anode is tied to PA0, so high level turns it on. */
#define PA0_LED_ON GPIO_PIN_SET
#define PA0_LED_OFF GPIO_PIN_RESET

/* RS485 transceiver direction: high for transmit, low for receive. */
#define RS485_DIR_TX GPIO_PIN_SET
#define RS485_DIR_RX GPIO_PIN_RESET

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
