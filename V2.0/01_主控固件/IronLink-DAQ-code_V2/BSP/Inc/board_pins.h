#ifndef BOARD_PINS_H
#define BOARD_PINS_H

#include "stm32h7xx_hal.h"

/* IronLink-DAQ V2.0, U2 STM32H743VIT6 (LQFP100). */
#define BOARD_LED_GPIO_Port GPIOC
#define BOARD_LED_Pin       GPIO_PIN_13

/* Debug UART */
#define BOARD_DEBUG_UART_TX_GPIO_Port       GPIOA
#define BOARD_DEBUG_UART_TX_Pin             GPIO_PIN_2
#define BOARD_DEBUG_UART_RX_GPIO_Port       GPIOA
#define BOARD_DEBUG_UART_RX_Pin             GPIO_PIN_3

/* QSPI NOR flash */
#define BOARD_QSPI_CLK_GPIO_Port            GPIOB
#define BOARD_QSPI_CLK_Pin                  GPIO_PIN_2
#define BOARD_QSPI_BK1_NCS_GPIO_Port        GPIOB
#define BOARD_QSPI_BK1_NCS_Pin              GPIO_PIN_6
#define BOARD_QSPI_BK1_IO0_GPIO_Port        GPIOD
#define BOARD_QSPI_BK1_IO0_Pin              GPIO_PIN_11
#define BOARD_QSPI_BK1_IO1_GPIO_Port        GPIOD
#define BOARD_QSPI_BK1_IO1_Pin              GPIO_PIN_12
#define BOARD_QSPI_BK1_IO2_GPIO_Port        GPIOE
#define BOARD_QSPI_BK1_IO2_Pin              GPIO_PIN_2
#define BOARD_QSPI_BK1_IO3_GPIO_Port        GPIOD
#define BOARD_QSPI_BK1_IO3_Pin              GPIO_PIN_13

/* RS485 */
#define BOARD_RS485_RX_GPIO_Port            GPIOA
#define BOARD_RS485_RX_Pin                  GPIO_PIN_9
#define BOARD_RS485_TX_GPIO_Port            GPIOA
#define BOARD_RS485_TX_Pin                  GPIO_PIN_10
#define BOARD_RS485_DIR_GPIO_Port           GPIOA
#define BOARD_RS485_DIR_Pin                 GPIO_PIN_12

/* W5500 Ethernet */
#define BOARD_W5500_CS_GPIO_Port            GPIOE
#define BOARD_W5500_CS_Pin                  GPIO_PIN_11
#define BOARD_W5500_SCLK_GPIO_Port          GPIOE
#define BOARD_W5500_SCLK_Pin                GPIO_PIN_12
#define BOARD_W5500_MISO_GPIO_Port          GPIOE
#define BOARD_W5500_MISO_Pin                GPIO_PIN_13
#define BOARD_W5500_MOSI_GPIO_Port          GPIOE
#define BOARD_W5500_MOSI_Pin                GPIO_PIN_14
#define BOARD_W5500_INT_GPIO_Port           GPIOE
#define BOARD_W5500_INT_Pin                 GPIO_PIN_15

/* MCU pad levels for an open load switch / de-energized coil.
 * A low T1/T2 turns the optocoupler on. Q10/Q6 then pull the MOS gate low. */
#define BOARD_RELAY_OFF_LEVEL               GPIO_PIN_SET
#define BOARD_TRANSISTOR_OFF_LEVEL          GPIO_PIN_RESET

/* Relay outputs */
#define BOARD_RELAY_OUT1_GPIO_Port          GPIOD
#define BOARD_RELAY_OUT1_Pin                GPIO_PIN_15
#define BOARD_RELAY_OUT2_GPIO_Port          GPIOD
#define BOARD_RELAY_OUT2_Pin                GPIO_PIN_14

/* Transistor outputs */
#define BOARD_TRANSISTOR_OUT1_GPIO_Port     GPIOA
#define BOARD_TRANSISTOR_OUT1_Pin           GPIO_PIN_11
#define BOARD_TRANSISTOR_OUT2_GPIO_Port     GPIOA
#define BOARD_TRANSISTOR_OUT2_Pin           GPIO_PIN_8

/* X1..X8 are wired one-to-one to DI1..DI8 on V2. */
#define BOARD_SWITCH_X1_GPIO_Port           GPIOB
#define BOARD_SWITCH_X1_Pin                 GPIO_PIN_13
#define BOARD_SWITCH_X2_GPIO_Port           GPIOB
#define BOARD_SWITCH_X2_Pin                 GPIO_PIN_14
#define BOARD_SWITCH_X3_GPIO_Port           GPIOB
#define BOARD_SWITCH_X3_Pin                 GPIO_PIN_15
#define BOARD_SWITCH_X4_GPIO_Port           GPIOD
#define BOARD_SWITCH_X4_Pin                 GPIO_PIN_10
#define BOARD_SWITCH_X5_GPIO_Port           GPIOB
#define BOARD_SWITCH_X5_Pin                 GPIO_PIN_1
#define BOARD_SWITCH_X6_GPIO_Port           GPIOE
#define BOARD_SWITCH_X6_Pin                 GPIO_PIN_8
#define BOARD_SWITCH_X7_GPIO_Port           GPIOE
#define BOARD_SWITCH_X7_Pin                 GPIO_PIN_9
#define BOARD_SWITCH_X8_GPIO_Port           GPIOB
#define BOARD_SWITCH_X8_Pin                 GPIO_PIN_12

/* ADC3 direct input at PC2_C, standard analog pin at PC1. */
#define BOARD_AI1_GPIO_Port                 GPIOC
#define BOARD_AI1_Pin                       GPIO_PIN_2
#define BOARD_AI2_GPIO_Port                 GPIOC
#define BOARD_AI2_Pin                       GPIO_PIN_1
#define BOARD_DO_I_MCU_GPIO_Port            GPIOA
#define BOARD_DO_I_MCU_Pin                  GPIO_PIN_4

#define BOARD_AI1_CHANNEL ADC_CHANNEL_0
#define BOARD_AI2_CHANNEL ADC_CHANNEL_11

/* U54 / U57, servo signals and the two MOTER header inputs. */
#define BOARD_MOTOR1_IN1_GPIO_Port          GPIOB
#define BOARD_MOTOR1_IN1_Pin                GPIO_PIN_4
#define BOARD_MOTOR1_IN2_GPIO_Port          GPIOB
#define BOARD_MOTOR1_IN2_Pin                GPIO_PIN_5
#define BOARD_MOTOR2_IN1_GPIO_Port          GPIOC
#define BOARD_MOTOR2_IN1_Pin                GPIO_PIN_8
#define BOARD_MOTOR2_IN2_GPIO_Port          GPIOC
#define BOARD_MOTOR2_IN2_Pin                GPIO_PIN_9
#define BOARD_SERVO1_GPIO_Port              GPIOA
#define BOARD_SERVO1_Pin                    GPIO_PIN_7
#define BOARD_SERVO2_GPIO_Port              GPIOA
#define BOARD_SERVO2_Pin                    GPIO_PIN_6
#define BOARD_SERVO3_GPIO_Port              GPIOA
#define BOARD_SERVO3_Pin                    GPIO_PIN_0
#define BOARD_SERVO4_GPIO_Port              GPIOA
#define BOARD_SERVO4_Pin                    GPIO_PIN_1
#define BOARD_MOTER_A_GPIO_Port             GPIOB
#define BOARD_MOTER_A_Pin                   GPIO_PIN_3
#define BOARD_MOTER_B_GPIO_Port             GPIOA
#define BOARD_MOTER_B_Pin                   GPIO_PIN_15

/* EG800Z-CN via TXB0104. EN pulses PWRKEY through Q14. */
#define BOARD_MODEM_TX_GPIO_Port            GPIOC
#define BOARD_MODEM_TX_Pin                  GPIO_PIN_10
#define BOARD_MODEM_RX_GPIO_Port            GPIOC
#define BOARD_MODEM_RX_Pin                  GPIO_PIN_11
#define BOARD_MODEM_KEY_GPIO_Port           GPIOC
#define BOARD_MODEM_KEY_Pin                 GPIO_PIN_12

/* AD7606, serial mode with CONVST A/B tied and two serial data outputs */
#define BOARD_AD7606_OS0_GPIO_Port          GPIOD
#define BOARD_AD7606_OS0_Pin                GPIO_PIN_4
#define BOARD_AD7606_OS1_GPIO_Port          GPIOD
#define BOARD_AD7606_OS1_Pin                GPIO_PIN_5
#define BOARD_AD7606_OS2_GPIO_Port          GPIOD
#define BOARD_AD7606_OS2_Pin                GPIO_PIN_6
#define BOARD_AD7606_RANGE_GPIO_Port        GPIOD
#define BOARD_AD7606_RANGE_Pin              GPIO_PIN_7
#define BOARD_AD7606_CONVST_GPIO_Port       GPIOD
#define BOARD_AD7606_CONVST_Pin             GPIO_PIN_8
#define BOARD_AD7606_RESET_GPIO_Port        GPIOD
#define BOARD_AD7606_RESET_Pin              GPIO_PIN_9
#define BOARD_AD7606_SCLK_GPIO_Port         GPIOE
#define BOARD_AD7606_SCLK_Pin               GPIO_PIN_3
#define BOARD_AD7606_DOUTA_GPIO_Port        GPIOE
#define BOARD_AD7606_DOUTA_Pin              GPIO_PIN_5
#define BOARD_AD7606_DOUTB_GPIO_Port        GPIOE
#define BOARD_AD7606_DOUTB_Pin              GPIO_PIN_4
#define BOARD_AD7606_CS_GPIO_Port           GPIOE
#define BOARD_AD7606_CS_Pin                 GPIO_PIN_6
#define BOARD_AD7606_BUSY_GPIO_Port         GPIOE
#define BOARD_AD7606_BUSY_Pin               GPIO_PIN_7

/* ESP32-C3, USART3 with SWAP */
#define BOARD_ESP32_RX_GPIO_Port            GPIOB
#define BOARD_ESP32_RX_Pin                  GPIO_PIN_10
#define BOARD_ESP32_TX_GPIO_Port            GPIOB
#define BOARD_ESP32_TX_Pin                  GPIO_PIN_11

#endif /* BOARD_PINS_H */
