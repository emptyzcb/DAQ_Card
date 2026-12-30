#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "bsp_analog_output.h"
#include "stm32h7xx_hal.h"

static uint32_t current_dac_code;
static uint32_t voltage_dac_code;

int main(void)
{
  BSP_ANALOG_OUTPUT_Init();
  assert(BSP_ANALOG_OUTPUT_GetCurrentUa() == 0U);
  assert(BSP_ANALOG_OUTPUT_GetVoltageMv() == 0U);
  BSP_ANALOG_OUTPUT_StartVoltageBreath(0U, 10000U, 6000U, 0U);
  BSP_ANALOG_OUTPUT_Process(0U);
  assert(BSP_ANALOG_OUTPUT_GetVoltageMv() == 0U && voltage_dac_code == 0U);
  BSP_ANALOG_OUTPUT_Process(1500U);
  assert(BSP_ANALOG_OUTPUT_GetVoltageMv() == 5000U);
  BSP_ANALOG_OUTPUT_StartVoltageBreath(0U, 10000U, 6000U, 1500U);
  BSP_ANALOG_OUTPUT_Process(3000U);
  assert(BSP_ANALOG_OUTPUT_GetVoltageMv() == 10000U && voltage_dac_code == 4095U);
  BSP_ANALOG_OUTPUT_Process(4500U);
  assert(BSP_ANALOG_OUTPUT_GetVoltageMv() == 5000U);
  BSP_ANALOG_OUTPUT_SetVoltageMv(2500U);
  BSP_ANALOG_OUTPUT_Process(6000U);
  assert(BSP_ANALOG_OUTPUT_GetVoltageMv() == 2500U);
  BSP_ANALOG_OUTPUT_StartCurrentBreath(4000U, 20000U, 4000U, 0U);
  BSP_ANALOG_OUTPUT_Process(0U);
  assert(BSP_ANALOG_OUTPUT_GetCurrentUa() == 4000U && current_dac_code > 800U);
  BSP_ANALOG_OUTPUT_StartCurrentBreath(4000U, 20000U, 4000U, 1000U);
  BSP_ANALOG_OUTPUT_Process(2000U);
  assert(BSP_ANALOG_OUTPUT_GetCurrentUa() == 20000U && current_dac_code == 4095U);
  BSP_ANALOG_OUTPUT_Process(4000U);
  assert(BSP_ANALOG_OUTPUT_GetCurrentUa() == 4000U);
  BSP_ANALOG_OUTPUT_AllOff();
  assert(BSP_ANALOG_OUTPUT_GetCurrentUa() == 0U && current_dac_code == 0U);
  assert(BSP_ANALOG_OUTPUT_GetVoltageMv() == 0U && voltage_dac_code == 0U);
  puts("Analog current breath tests passed");
  return 0;
}

void HAL_GPIO_Init(void *port, GPIO_InitTypeDef *config) { (void)port; (void)config; }
int HAL_DAC_Init(DAC_HandleTypeDef *dac) { (void)dac; return 0; }
int HAL_DAC_ConfigChannel(DAC_HandleTypeDef *dac, DAC_ChannelConfTypeDef *config, uint32_t channel)
{ (void)dac; (void)config; (void)channel; return 0; }
int HAL_DAC_Start(DAC_HandleTypeDef *dac, uint32_t channel)
{ (void)dac; (void)channel; return 0; }
int HAL_DAC_SetValue(DAC_HandleTypeDef *dac, uint32_t channel, uint32_t alignment, uint32_t value)
{ (void)dac; (void)alignment; if (channel == DAC_CHANNEL_1) current_dac_code = value;
  if (channel == DAC_CHANNEL_2) voltage_dac_code = value; return 0; }
