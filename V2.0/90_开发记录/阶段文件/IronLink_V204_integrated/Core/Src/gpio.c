/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    gpio.c
  * @brief   This file provides code for the configuration
  *          of all used GPIO pins.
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

/* Includes ------------------------------------------------------------------*/
#include "gpio.h"

/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/*----------------------------------------------------------------------------*/
/* Configure GPIO                                                             */
/*----------------------------------------------------------------------------*/
/* USER CODE BEGIN 1 */

/* USER CODE END 1 */

/* Preload every inactive level before changing MODER. No PWM at boot. */
static void board_output(GPIO_TypeDef *port, uint16_t pins, GPIO_PinState idle)
{
  GPIO_InitTypeDef gpio = {0};
  HAL_GPIO_WritePin(port, pins, idle);
  gpio.Pin = pins;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(port, &gpio);
}

void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef gpio = {0};
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  board_output(GPIOB, BOARD_MOTOR1_IN1_Pin | BOARD_MOTOR1_IN2_Pin, GPIO_PIN_RESET);
  board_output(GPIOC, BOARD_MOTOR2_IN1_Pin | BOARD_MOTOR2_IN2_Pin, GPIO_PIN_RESET);
  board_output(GPIOA, BOARD_SERVO1_Pin | BOARD_SERVO2_Pin |
                      BOARD_SERVO3_Pin | BOARD_SERVO4_Pin, GPIO_PIN_RESET);
  board_output(GPIOD, BOARD_RELAY_OUT1_Pin | BOARD_RELAY_OUT2_Pin, BOARD_RELAY_OFF_LEVEL);
  board_output(GPIOA, BOARD_TRANSISTOR_OUT1_Pin | BOARD_TRANSISTOR_OUT2_Pin, BOARD_TRANSISTOR_OFF_LEVEL);
  board_output(BOARD_MODEM_KEY_GPIO_Port, BOARD_MODEM_KEY_Pin, GPIO_PIN_RESET);
  board_output(RS485_DIR_GPIO_Port, RS485_DIR_Pin, RS485_DIR_RX);
  board_output(BOARD_W5500_CS_GPIO_Port, BOARD_W5500_CS_Pin, GPIO_PIN_SET);
  gpio.Pin = BOARD_W5500_INT_Pin;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(BOARD_W5500_INT_GPIO_Port, &gpio);
}

/* USER CODE BEGIN 2 */

/* USER CODE END 2 */
