/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
#include "main.h"
#include "cmsis_os.h"
#include "fdcan.h"
#include "spi.h"
#include "usart.h"
#include "gpio.h"
#include "rs485_uart.h"
#include "FreeRTOS.h"
#include "task.h"
#include "Task_modbus_rtu.h"
#include "Task_io_logic.h"
#include "Task_digital_io.h"
#include "digital_io_service.h"
#include "bsp_digital_io.h"
#include "io_config_storage.h"
#include "ad7606_service.h"
#include "bsp_ad7606.h"
#include "bsp_console.h"
#include "bsp_max31865.h"
#include "bsp_w25q128.h"
#include "bsp_analog_output.h"
#include "bsp_analog_output_test.h"
#include "bsp_can_test.h"
#include "bsp_digital_input_test.h"
#include "app_eth_test.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
void MX_FREERTOS_Init(void);
void Task_ad7606(void *arg);

#if APP_AD7606_DIAGNOSTIC_ONLY
/*
 * AD7606 最小化 SPI 连接测试
 * --------------------------
 * 仅初始化调试串口（USART2）与 AD7606（GPIO 模拟串行接口），
 * 不启动 RTOS、不初始化 RS485（USART1）与以太网（SPI4/W5500）。
 *
 * 测试流程：
 *   1. 初始化 AD7606：量程 10V、无过采样、上电复位；
 *   2. 自检：触发一次转换，等待 BUSY 拉高/拉低后串行读出 8 通道，
 *      据此判断 SPI 数据链路是否打通；
 *   3. 连续采样循环：每秒读取一次完整转换结果，直接打印 8 路的
 *      16 位原始字、有符号十进制值和按 +/-10V 量程换算的电压。
 *
 * 诊断输出刻意不做平均、通道用途换算或悬空判断，避免上层算法掩盖
 * 串行位序、符号位和 DOUTA/DOUTB 映射问题。
 */

/* 电流输出呼吸参数：I_OUT1(PA4/DAC1_CH1) 按三角波在 4~20mA 间往复，
 * AD7606 CH1/CH2（电流采样链路）同步回采验证跟随性。 */
#define AO_BREATH_LO_UA          4000U   /* 4.000 mA */
#define AO_BREATH_HI_UA          20000U  /* 20.00 mA */
#define AO_BREATH_PERIOD_MS      8000U   /* 完整周期 8s（三角波：4s升/4s降） */
#define AO_BREATH_WINDOW_MS      800U    /* 采样窗口耗时 8样本 x 100ms */
#define AD7606_RANGE_HOLD_MS      3000U   /* RANGE 每档保持3秒，便于直接测量芯片管脚 */
/* 打印一根串行数据线承载的四路转换结果。
 * first_channel_index=0 对应 DOUTA/CH1~CH4，=4 对应 DOUTB/CH5~CH8。 */
static void AD7606_Diagnostic_PrintBank(const char *bank_name,
                                       const BSP_AD7606_Sample *sample,
                                       uint32_t first_channel_index)
{
  char line[224];
  int length;
  uint32_t offset;

  length = snprintf(line, sizeof(line), "[AD7606-%s] ", bank_name);
  for (offset = 0U; (offset < 4U) && (length > 0) && (length < (int)sizeof(line)); offset++)
  {
    uint32_t channel = first_channel_index + offset;
    int32_t raw = (int32_t)sample->raw[channel];
    int32_t mv = sample->mv[channel];
    uint32_t mv_abs = (mv < 0L) ? (uint32_t)(-mv) : (uint32_t)mv;

    length += snprintf(line + length, sizeof(line) - (size_t)length,
                       "CH%lu=0x%04X(%ld,%c%lu.%03luV)%s",
                       (unsigned long)(channel + 1U),
                       (unsigned int)(uint16_t)sample->raw[channel],
                       (long)raw,
                       (mv < 0L) ? '-' : '+',
                       (unsigned long)(mv_abs / 1000U),
                       (unsigned long)(mv_abs % 1000U),
                       (offset == 3U) ? "\r\n" : " ");
  }

  if ((length > 0) && (length < (int)sizeof(line)))
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
  }
}

static void AD7606_Diagnostic_Run(void)
{
  BSP_AD7606_Sample sample;
  BSP_AD7606_TestResult result;
  GPIO_PinState busy_idle;
  GPIO_PinState busy_pullup;
  GPIO_PinState conv_low;
  GPIO_PinState conv_high;
  GPIO_PinState dout_a;
  GPIO_PinState dout_b;
  GPIO_PinState range_readback;
  char line[192];
  int length;

  BSP_CONSOLE_Init();
  BSP_AD7606_Init(BSP_AD7606_RANGE_10V, BSP_AD7606_OS_NONE);

  /* 初始化电流输出：I_OUT1(PA4/DAC1_CH1) -> LM358+SS8050 恒流 -> 外接电流采样链路 -> AD7606 CH1/CH2 */
  BSP_ANALOG_OUTPUT_Init();

  (void)BSP_CONSOLE_Write((const uint8_t *)
    "\r\n[AD7606-DIAG] minimal SPI link test: USART2 + AD7606 only\r\n"
    "[AD7606-DIAG] I_OUT1 fixed 20mA, watch CH2 sampling\r\n"
    "[AD7606-DIAG] RANGE alternates 3.3V/0V every 3 seconds\r\n",
    (uint16_t)(sizeof("\r\n[AD7606-DIAG] minimal SPI link test: USART2 + AD7606 only\r\n"
                     "[AD7606-DIAG] I_OUT1 fixed 20mA, watch CH2 sampling\r\n"
                     "[AD7606-DIAG] RANGE alternates 3.3V/0V every 3 seconds\r\n") - 1U));

  /* ---- 电气链路诊断：一次烧录区分故障模式 ----
   * BUSY idle/pullup : 上拉后仍为高 → 芯片未参与工作（未焊/未供电/BUSY断线）；
   *                    上拉后为低   → 芯片上电且在工作，问题在 CONVST 触发链路；
   * CONVST 回读 0/1  : GPIO 输出正常翻转；读不到翻转 → 引脚配置或外部拉死；
   * DOUT_A/B 空闲电平: 芯片未上电时通常为低。 */
  busy_idle   = HAL_GPIO_ReadPin(BSP_AD7606_BUSY_GPIO_Port, BSP_AD7606_BUSY_Pin);
  busy_pullup = BSP_AD7606_ProbeBusyWithPullup();
  dout_a      = HAL_GPIO_ReadPin(BSP_AD7606_DOUTA_GPIO_Port, BSP_AD7606_DOUTA_Pin);
  dout_b      = HAL_GPIO_ReadPin(BSP_AD7606_DOUTB_GPIO_Port, BSP_AD7606_DOUTB_Pin);

  HAL_GPIO_WritePin(BSP_AD7606_CONVST_GPIO_Port, BSP_AD7606_CONVST_Pin, GPIO_PIN_RESET);
  HAL_Delay(1U);
  conv_low  = HAL_GPIO_ReadPin(BSP_AD7606_CONVST_GPIO_Port, BSP_AD7606_CONVST_Pin);
  HAL_GPIO_WritePin(BSP_AD7606_CONVST_GPIO_Port, BSP_AD7606_CONVST_Pin, GPIO_PIN_SET);
  HAL_Delay(1U);
  conv_high = HAL_GPIO_ReadPin(BSP_AD7606_CONVST_GPIO_Port, BSP_AD7606_CONVST_Pin);

  length = snprintf(line, sizeof(line),
    "[AD7606-DIAG] link: BUSY_idle=%u BUSY_pullup=%u CONVST_rw=%u/%u DOUT_A=%u DOUT_B=%u\r\n",
    (unsigned int)busy_idle, (unsigned int)busy_pullup,
    (unsigned int)conv_low, (unsigned int)conv_high,
    (unsigned int)dout_a, (unsigned int)dout_b);
  if ((length > 0) && (length < (int)sizeof(line)))
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
  }

  /* 自检：触发转换并读出 8 通道，验证 DOUT 数据链路 */
  result = BSP_AD7606_RunSelfTest(&sample, 50U);
  switch (result)
  {
    case BSP_AD7606_TEST_PASS:
      (void)BSP_CONSOLE_Write((const uint8_t *)"[AD7606-DIAG] self-test PASS: 8ch read OK\r\n",
        (uint16_t)(sizeof("[AD7606-DIAG] self-test PASS: 8ch read OK\r\n") - 1U));
      break;
    case BSP_AD7606_TEST_BUSY_STUCK_HIGH:
      (void)BSP_CONSOLE_Write((const uint8_t *)"[AD7606-DIAG] FAIL: BUSY stuck HIGH (check wiring/power)\r\n",
        (uint16_t)(sizeof("[AD7606-DIAG] FAIL: BUSY stuck HIGH (check wiring/power)\r\n") - 1U));
      break;
    case BSP_AD7606_TEST_BUSY_DID_NOT_ASSERT:
      (void)BSP_CONSOLE_Write((const uint8_t *)"[AD7606-DIAG] FAIL: BUSY never asserted (check CONVST)\r\n",
        (uint16_t)(sizeof("[AD7606-DIAG] FAIL: BUSY never asserted (check CONVST)\r\n") - 1U));
      break;
    case BSP_AD7606_TEST_BUSY_TIMEOUT:
      (void)BSP_CONSOLE_Write((const uint8_t *)"[AD7606-DIAG] FAIL: BUSY did not clear (conversion timeout)\r\n",
        (uint16_t)(sizeof("[AD7606-DIAG] FAIL: BUSY did not clear (conversion timeout)\r\n") - 1U));
      break;
    default:
      (void)BSP_CONSOLE_Write((const uint8_t *)"[AD7606-DIAG] FAIL: all channels stuck at 0/-1 (check SCLK/DOUT)\r\n",
        (uint16_t)(sizeof("[AD7606-DIAG] FAIL: all channels stuck at 0/-1 (check SCLK/DOUT)\r\n") - 1U));
      break;
  }

  /* 固定最大电流输出：I_OUT1 = 20.000mA（用于链路排查，对比外部实测输入）。 */
  (void)BSP_ANALOG_OUTPUT_SetCurrentUa(AO_BREATH_HI_UA);

  for (;;)
  {
    BSP_AD7606_SetRange(BSP_AD7606_RANGE_10V);
    HAL_Delay(1U);
    BSP_AD7606_Reset();
    range_readback = HAL_GPIO_ReadPin(BSP_AD7606_RANGE_GPIO_Port, BSP_AD7606_RANGE_Pin);
    length = snprintf(line, sizeof(line),
                      "\r\n[AD7606-RANGE] selected=+/-10V pin=%u hold=3s\r\n",
                      (unsigned int)range_readback);
    if ((length > 0) && (length < (int)sizeof(line)))
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
    }
    HAL_Delay(AD7606_RANGE_HOLD_MS);

    memset(&sample, 0, sizeof(sample));
    if (BSP_AD7606_ReadSample(&sample, 50U) == 0)
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)"[AD7606-DIAG] sample timeout: BUSY stuck or conversion failed\r\n",
        (uint16_t)(sizeof("[AD7606-DIAG] sample timeout: BUSY stuck or conversion failed\r\n") - 1U));
      HAL_Delay(500U);
      continue;
    }

    AD7606_Diagnostic_PrintBank("DOUTA", &sample, 0U);
    AD7606_Diagnostic_PrintBank("DOUTB", &sample, 4U);

    BSP_AD7606_SetRange(BSP_AD7606_RANGE_5V);
    HAL_Delay(1U);
    BSP_AD7606_Reset();
    range_readback = HAL_GPIO_ReadPin(BSP_AD7606_RANGE_GPIO_Port, BSP_AD7606_RANGE_Pin);
    length = snprintf(line, sizeof(line),
                      "[AD7606-RANGE] selected=+/-5V pin=%u hold=3s\r\n",
                      (unsigned int)range_readback);
    if ((length > 0) && (length < (int)sizeof(line)))
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
    }
    HAL_Delay(AD7606_RANGE_HOLD_MS);

    memset(&sample, 0, sizeof(sample));
    if (BSP_AD7606_ReadSample(&sample, 50U) == 0)
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)"[AD7606-DIAG] sample timeout: BUSY stuck or conversion failed\r\n",
        (uint16_t)(sizeof("[AD7606-DIAG] sample timeout: BUSY stuck or conversion failed\r\n") - 1U));
      HAL_Delay(500U);
      continue;
    }

    AD7606_Diagnostic_PrintBank("DOUTA", &sample, 0U);
    AD7606_Diagnostic_PrintBank("DOUTB", &sample, 4U);
    HAL_Delay(1000U);
  }
}
#endif

#if APP_RS485_TX_LOG_ONLY
static void RS485_TxLog_Test_Run(void)
{
  static const uint8_t message[] = "RS485 TX TEST: USART1 link alive\r\n";

  for (;;)
  {
    HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, RS485_DIR_TX);
    (void)HAL_UART_Transmit(&huart1,
                            (uint8_t *)message,
                            (uint16_t)(sizeof(message) - 1U),
                            1000U);
    HAL_GPIO_WritePin(RS485_DIR_GPIO_Port, RS485_DIR_Pin, RS485_DIR_RX);
    HAL_Delay(1000U);
  }
}
#endif

#if APP_RS485_RX_LED_ONLY
static void RS485_RxLed_Test_Run(void)
{
  uint8_t frame[RS485_UART_FRAME_MAX_SIZE];
  uint16_t frame_length;
  uint32_t last_rx_tick = 0U;

  RS485_UART_Init();

  for (;;)
  {
    uint32_t now = HAL_GetTick();

    frame_length = 0U;
    if (RS485_UART_TryReceiveFrame(frame,
                                   (uint16_t)sizeof(frame),
                                   &frame_length) > 0)
    {
      last_rx_tick = now;
      HAL_GPIO_WritePin(PA0_LED_GPIO_Port, PA0_LED_Pin, PA0_LED_ON);
    }

    if ((last_rx_tick == 0U) || ((now - last_rx_tick) >= 1500U))
    {
      HAL_GPIO_WritePin(PA0_LED_GPIO_Port, PA0_LED_Pin, PA0_LED_OFF);
    }

    HAL_Delay(1U);
  }
}
#endif

#if APP_RS485_MINIMAL_MODBUS_ONLY
static void RS485_MinimalModbus_Test_Run(void)
{
  osKernelInitialize();
  RS485_UART_Init();
  BSP_CONSOLE_Init();

  if (xTaskCreate(Task_modbus_rtu,
                  "Task_modbus_rtu",
                  512U,
                  NULL,
                  4U,
                  NULL) != pdPASS)
  {
    Error_Handler();
  }

  osKernelStart();

  for (;;)
  {
  }
}
#endif
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize only USART1 for the temporary RS485 path test. */
#if APP_DIGITAL_INPUT_DIAGNOSTIC_ONLY
  /* 八路数字输入最小测试：仅启动调试串口和数字IO，不启动RTOS及通信业务。 */
  MX_USART2_UART_Init();
  BSP_DIGITAL_INPUT_Diagnostic_Run();
#elif APP_ETHERNET_DIAGNOSTIC_ONLY
  /* W5500 minimal test owns SPI4 pins and runs without RTOS or other services. */
  MX_USART2_UART_Init();
  ETH_Test_Run();
#elif APP_CAN_DIAGNOSTIC_ONLY
  /* CAN1测试只初始化调试串口和FDCAN1，不启动RTOS及其他业务模块。 */
  MX_USART2_UART_Init();
  MX_FDCAN1_Init();
  BSP_CAN_Diagnostic_Run();
#elif APP_ANALOG_OUTPUT_DIAGNOSTIC_ONLY
  /* 电流闭环测试只初始化USART2，测试模块接管DAC1和AD7606。 */
  MX_USART2_UART_Init();
  BSP_ANALOG_OUTPUT_Diagnostic_Run();
#elif APP_W25Q128_DIAGNOSTIC_ONLY
  /* W25Q128测试自行初始化QSPI引脚，避免启动其他板载功能。 */
  MX_USART2_UART_Init();
  BSP_W25Q128_Diagnostic_Run();
#elif APP_MAX31865_DIAGNOSTIC_ONLY
  /* MAX31865测试自行初始化PB12~PB15，避免通用GPIO初始化吸合继电器。 */
  MX_USART2_UART_Init();
  MX_SPI2_Init();
  BSP_MAX31865_Diagnostic_Run();
#elif APP_AD7606_DIAGNOSTIC_ONLY
  /* 最小化 SPI 连接测试：仅调试串口(USART2) + AD7606。
   * AD7606 驱动自行初始化所需 GPIOD/GPIOE 引脚，不启用
   * 全局 GPIO（避免碰 RS485/以太网等无关引脚），不启动 RTOS。 */
  MX_USART2_UART_Init();
  AD7606_Diagnostic_Run();
#elif APP_RS485_TX_LOG_ONLY
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  RS485_TxLog_Test_Run();
#elif APP_RS485_RX_LED_ONLY
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  RS485_RxLed_Test_Run();
#elif APP_RS485_MINIMAL_MODBUS_ONLY
  MX_GPIO_Init();
  MX_USART1_UART_Init();
  MX_USART2_UART_Init();
  RS485_MinimalModbus_Test_Run();
#elif APP_IO_LOGIC_VM_ONLY
  /* 联合控制器联调：数字 IO（含脉冲计数）+ RS485 Modbus + IO 逻辑虚拟机 */
  MX_GPIO_Init();
  MX_SPI1_Init();
  MX_USART2_UART_Init();
  MX_USART1_UART_Init();
  MX_USART3_UART_Init();
  MX_FDCAN1_Init();
  DIGITAL_IO_SERVICE_Init();
  DIGITAL_IO_SERVICE_AllOutputsOff();
  BSP_ANALOG_OUTPUT_Init();
  IO_CONFIG_Init();

  osKernelInitialize();
  MX_FREERTOS_Init();

  /* 追加联合控制器核心任务（Modbus 从站、IO 逻辑虚拟机、数字 IO 采集） */
  if ((xTaskCreate(Task_io_logic, "io_logic", 768U, NULL, 5U, NULL) != pdPASS) ||
      (xTaskCreate(Task_digital_io, "dig_io", 512U, NULL, 4U, NULL) != pdPASS))
  {
    Error_Handler();
  }

  osKernelStart();
  for (;;)
  {
  }
#else
  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_SPI1_Init();
  MX_USART2_UART_Init();
  MX_USART1_UART_Init();  /* RS485: keep enabled in normal mode too (TX/RX swapped) */
  MX_USART3_UART_Init();
  MX_FDCAN1_Init();
  DIGITAL_IO_SERVICE_Init();
  DIGITAL_IO_SERVICE_AllOutputsOff();
  IO_CONFIG_Init();
  /* USER CODE BEGIN 2 */

  /* USER CODE END 2 */

  /* Init scheduler */
  osKernelInitialize();  /* Call init function for freertos objects (in cmsis_os2.c) */
  MX_FREERTOS_Init();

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
#endif
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 5;
  RCC_OscInitStruct.PLL.PLLN = 96;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  RCC_OscInitStruct.PLL.PLLR = 2;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_2;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x0;
  MPU_InitStruct.Size = MPU_REGION_SIZE_4GB;
  MPU_InitStruct.SubRegionDisable = 0x87;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_NO_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM1 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM1)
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
