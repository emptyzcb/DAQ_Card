#include "bsp_max31865.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "board_pins.h"
#include "bsp_console.h"
#include "spi.h"

#define MAX31865_REG_CONFIG       0x00U
#define MAX31865_REG_RTD_MSB      0x01U
#define MAX31865_REG_RTD_LSB      0x02U
#define MAX31865_REG_FAULT_STATUS 0x07U

/*
 * 当前硬件验证采用三线 PT100 接法：两根同色线分别接 FORCE、RTD+，
 * 另一根线接 RTD-。bit4=1 表示三线补偿模式，自动转换并启用50 Hz抑制。
 */
#define MAX31865_TEST_CONFIG      0xD3U
#define MAX31865_CONFIG_READBACK  0xD1U

/*
 * PT100 计算参数：原理图中的参考电阻为 400 ohm，PT100 标准参数为
 * R0=100 ohm、A=3.9083e-3、B=-5.775e-7。温度换算采用 Callendar-Van
 * Dusen 方程，覆盖 PT100 的正温区；负温区使用二分法求解完整方程。
 */
#define MAX31865_REFERENCE_RESISTANCE_OHM 400.0f
#define MAX31865_RTD_R0_OHM              100.0f
#define MAX31865_RTD_A                   3.9083e-3f
#define MAX31865_RTD_B                  -5.775e-7f
#define MAX31865_RTD_C                  -4.183e-12f

static void max31865_cs(uint8_t active)
{
  HAL_GPIO_WritePin(BOARD_PT100_CS_GPIO_Port,
                    BOARD_PT100_CS_Pin,
                    (active != 0U) ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static uint8_t max31865_spi_transfer(uint8_t tx)
{
  uint8_t rx = 0U;

  (void)HAL_SPI_TransmitReceive(&hspi2, &tx, &rx, 1U, 100U);
  return rx;
}

static void max31865_write_register(uint8_t address, uint8_t value)
{
  max31865_cs(1U);
  (void)max31865_spi_transfer((uint8_t)(address | 0x80U));
  (void)max31865_spi_transfer(value);
  max31865_cs(0U);
}

static uint8_t max31865_read_register(uint8_t address)
{
  uint8_t value;

  max31865_cs(1U);
  (void)max31865_spi_transfer((uint8_t)(address & 0x7FU));
  value = max31865_spi_transfer(0x00U);
  max31865_cs(0U);
  return value;
}

static void max31865_led_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
  gpio.Pin = GPIO_PIN_0;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &gpio);
}

static void max31865_led_set(uint8_t on)
{
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0,
                    (on != 0U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void max31865_show_communication_result(uint8_t success)
{
  uint8_t index;

  max31865_led_set(0U);
  if (success == 0U)
  {
    return;
  }

  /* 通信成功：快速闪两次，再慢闪一次。PA0高电平点亮LED。 */
  for (index = 0U; index < 2U; index++)
  {
    max31865_led_set(1U);
    HAL_Delay(100U);
    max31865_led_set(0U);
    HAL_Delay(100U);
  }

  max31865_led_set(1U);
  HAL_Delay(500U);
  max31865_led_set(0U);
  HAL_Delay(500U);
}

static void max31865_print_fault(uint8_t fault)
{
  char line[192];
  int length = snprintf(line, sizeof(line),
                        "[MAX31865] fault=0x%02X RTD_HIGH=%u RTD_LOW=%u "
                        "REFIN_HIGH=%u REFIN_LOW=%u RTDIN_LOW=%u "
                        "OV_UV=%u\r\n",
                        fault,
                        (unsigned int)((fault >> 6) & 1U),
                        (unsigned int)((fault >> 5) & 1U),
                        (unsigned int)((fault >> 4) & 1U),
                        (unsigned int)((fault >> 3) & 1U),
                        (unsigned int)((fault >> 2) & 1U),
                        (unsigned int)((fault >> 1) & 1U));

  if ((length > 0) && (length < (int)sizeof(line)))
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
  }
}

static float max31865_code_to_resistance(uint16_t rtd_code)
{
  return ((float)rtd_code * MAX31865_REFERENCE_RESISTANCE_OHM) / 32768.0f;
}

static float max31865_resistance_to_temperature(float resistance_ohm)
{
  float low = -200.0f;
  float high = 850.0f;
  uint8_t index;

  /* 正温区直接使用二次方程，精度足够且计算量小。 */
  if (resistance_ohm >= MAX31865_RTD_R0_OHM)
  {
    float discriminant = (MAX31865_RTD_A * MAX31865_RTD_A) -
                         (4.0f * MAX31865_RTD_B *
                          (1.0f - (resistance_ohm /
                                   MAX31865_RTD_R0_OHM)));
    if (discriminant <= 0.0f)
    {
      return -999.0f;
    }
    return (-MAX31865_RTD_A + sqrtf(discriminant)) /
           (2.0f * MAX31865_RTD_B);
  }

  /* 负温区求解 R=R0*(1+A*T+B*T^2+C*(T-100)*T^3)。 */
  for (index = 0U; index < 24U; index++)
  {
    float middle = (low + high) * 0.5f;
    float calculated = MAX31865_RTD_R0_OHM *
                       (1.0f + (MAX31865_RTD_A * middle) +
                        (MAX31865_RTD_B * middle * middle) +
                        (MAX31865_RTD_C * (middle - 100.0f) *
                         middle * middle * middle));

    if (calculated < resistance_ohm)
    {
      low = middle;
    }
    else
    {
      high = middle;
    }
  }
  return (low + high) * 0.5f;
}

void BSP_MAX31865_Diagnostic_Run(void)
{
  GPIO_InitTypeDef gpio = {0};
  char line[224];
  uint8_t config_before;
  uint8_t config_after;
  uint8_t rtd_msb;
  uint8_t rtd_lsb;
  uint8_t fault;
  uint16_t rtd_code;
  uint16_t rtd_data;
  float resistance_ohm;
  float temperature_c;
  char temperature_text[32];
  int length;

  __HAL_RCC_GPIOB_CLK_ENABLE();
  max31865_led_init();

  gpio.Pin = BOARD_PT100_CS_Pin;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(BOARD_PT100_CS_GPIO_Port, &gpio);

  HAL_GPIO_WritePin(BOARD_PT100_CS_GPIO_Port, BOARD_PT100_CS_Pin, GPIO_PIN_SET);

  BSP_CONSOLE_Init();
  (void)BSP_CONSOLE_Write((const uint8_t *)
    "\r\n[MAX31865] standalone SPI communication and PT100 temperature test\r\n"
    "[MAX31865] PT100 mode: 3-wire, reference=400 ohm\r\n"
    "[MAX31865] hardware SPI2 pins: CS=PB12 SCLK=PB13 MISO=PB14 MOSI=PB15\r\n",
    (uint16_t)(sizeof("\r\n[MAX31865] standalone SPI communication and PT100 temperature test\r\n"
                    "[MAX31865] PT100 mode: 3-wire, reference=400 ohm\r\n"
                    "[MAX31865] hardware SPI2 pins: CS=PB12 SCLK=PB13 MISO=PB14 MOSI=PB15\r\n") - 1U));

  /*
   * MAX31865只在启动阶段配置一次。连续转换启动后，采样循环只读取
   * 数据寄存器，避免重复写配置打断ADC状态机或重新建立模拟偏置。
   */
  config_before = max31865_read_register(MAX31865_REG_CONFIG);
  max31865_write_register(MAX31865_REG_CONFIG, MAX31865_TEST_CONFIG);
  HAL_Delay(200U);
  config_after = max31865_read_register(MAX31865_REG_CONFIG);

  length = snprintf(line, sizeof(line),
                    "[MAX31865] init CFG before=0x%02X after=0x%02X expected=0x%02X\r\n",
                    config_before,
                    config_after,
                    MAX31865_CONFIG_READBACK);
  if ((length > 0) && (length < (int)sizeof(line)))
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
  }

  for (;;)
  {
    config_after = max31865_read_register(MAX31865_REG_CONFIG);
    rtd_msb = max31865_read_register(MAX31865_REG_RTD_MSB);
    rtd_lsb = max31865_read_register(MAX31865_REG_RTD_LSB);
    fault = max31865_read_register(MAX31865_REG_FAULT_STATUS);
    rtd_data = (uint16_t)(((uint16_t)rtd_msb << 8) | rtd_lsb);
    rtd_code = (uint16_t)(rtd_data >> 1);
    resistance_ohm = max31865_code_to_resistance(rtd_code);
    temperature_c = (fault == 0U) ?
                    max31865_resistance_to_temperature(resistance_ohm) :
                    -999.0f;
    if (temperature_c < -900.0f)
    {
      (void)snprintf(temperature_text, sizeof(temperature_text), "INVALID");
    }
    else
    {
      (void)snprintf(temperature_text, sizeof(temperature_text), "%.2f C",
                     (double)temperature_c);
    }

    length = snprintf(line, sizeof(line),
                      "[MAX31865] RTD_CODE=%u RESISTANCE=%.3f ohm "
                      "TEMPERATURE=%s FAULT=%s "
                      "CFG=0x%02X\r\n",
                      (unsigned int)rtd_code,
                      (double)resistance_ohm,
                      temperature_text,
                      (fault == 0U) ? "NONE" : "PRESENT",
                      config_after);
    if ((length > 0) && (length < (int)sizeof(line)))
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
    }
    max31865_print_fault(fault);
    max31865_show_communication_result(
        (config_after == MAX31865_CONFIG_READBACK) ? 1U : 0U);

    HAL_Delay(200U);
  }
}
