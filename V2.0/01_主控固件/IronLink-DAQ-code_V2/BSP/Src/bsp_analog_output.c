#include "bsp_analog_output.h"

#include <stddef.h>
#include "board_pins.h"
#include "board_v2.h"
#include "stm32h7xx_hal.h"

#define ANALOG_DAC_REFERENCE_MV BOARD_V2_VREF_MV
#define ANALOG_DAC_MAX_CODE     4095U
#define ANALOG_CURRENT_MAX_UA   20000U
typedef struct
{
  uint16_t minimum_ua;
  uint16_t maximum_ua;
  uint16_t cycle_ms;
  uint32_t start_ms;
  uint8_t active;
} BSP_ANALOG_OUTPUT_BreathState;

static DAC_HandleTypeDef analog_dac;
static BSP_ANALOG_OUTPUT_BreathState current_breath_state;
static uint16_t current_output_ua;

void HAL_DAC_MspInit(DAC_HandleTypeDef *hdac)
{
  GPIO_InitTypeDef gpio = {0};
  if ((hdac == NULL) || (hdac->Instance != DAC1)) return;
  __HAL_RCC_DAC12_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  gpio.Pin = BOARD_DO_I_MCU_Pin;
  gpio.Mode = GPIO_MODE_ANALOG;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &gpio);
}

static uint32_t analog_mv_to_code(uint32_t millivolts)
{
  if (millivolts >= ANALOG_DAC_REFERENCE_MV) return ANALOG_DAC_MAX_CODE;
  return (millivolts * ANALOG_DAC_MAX_CODE) / ANALOG_DAC_REFERENCE_MV;
}

static void analog_set_dac(uint32_t channel, uint32_t millivolts)
{
  (void)HAL_DAC_SetValue(&analog_dac, channel, DAC_ALIGN_12B_R,
                         analog_mv_to_code(millivolts));
}

static uint32_t analog_smoothstep(uint32_t position)
{
  return (position * position * (3000U - (2U * position))) / 1000000U;
}

void BSP_ANALOG_OUTPUT_Init(void)
{
  DAC_ChannelConfTypeDef config = {0};
  analog_dac.Instance = DAC1;
  (void)HAL_DAC_Init(&analog_dac);
  config.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
  config.DAC_Trigger = DAC_TRIGGER_NONE;
  config.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
  config.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_DISABLE;
  config.DAC_UserTrimming = DAC_TRIMMING_FACTORY;
  (void)HAL_DAC_ConfigChannel(&analog_dac, &config, DAC_CHANNEL_1);
  (void)HAL_DAC_Start(&analog_dac, DAC_CHANNEL_1);
  BSP_ANALOG_OUTPUT_AllOff();
}

void BSP_ANALOG_OUTPUT_SetCurrentUa(uint16_t current_ua)
{
  uint32_t limited = current_ua > ANALOG_CURRENT_MAX_UA ?
                     ANALOG_CURRENT_MAX_UA : current_ua;
  current_breath_state.active = 0U;
  current_output_ua = (uint16_t)limited;
  analog_set_dac(DAC_CHANNEL_1, (limited * 165U) / 1000U);
}

uint16_t BSP_ANALOG_OUTPUT_GetCurrentUa(void)
{
  return current_output_ua;
}

void BSP_ANALOG_OUTPUT_SetVoltageMv(uint16_t voltage_mv)
{
  /* V2 has no UO stage. Keep the legacy API inert. */
  (void)voltage_mv;
}

uint16_t BSP_ANALOG_OUTPUT_GetVoltageMv(void)
{
  return 0U;
}

void BSP_ANALOG_OUTPUT_StartVoltageBreath(uint16_t minimum_mv,
                                         uint16_t maximum_mv,
                                         uint16_t cycle_ms,
                                         uint32_t now_ms)
{
  (void)minimum_mv;
  (void)maximum_mv;
  (void)cycle_ms;
  (void)now_ms;
}

void BSP_ANALOG_OUTPUT_StartCurrentBreath(uint16_t minimum_ua,
                                         uint16_t maximum_ua,
                                         uint16_t cycle_ms,
                                         uint32_t now_ms)
{
  if ((minimum_ua > maximum_ua) || (maximum_ua > ANALOG_CURRENT_MAX_UA) ||
      (cycle_ms < 20U)) return;
  if ((current_breath_state.active != 0U) &&
      (current_breath_state.minimum_ua == minimum_ua) &&
      (current_breath_state.maximum_ua == maximum_ua) &&
      (current_breath_state.cycle_ms == cycle_ms)) return;
  current_breath_state.minimum_ua = minimum_ua;
  current_breath_state.maximum_ua = maximum_ua;
  current_breath_state.cycle_ms = cycle_ms;
  current_breath_state.start_ms = now_ms;
  current_breath_state.active = 1U;
}

void BSP_ANALOG_OUTPUT_Process(uint32_t now_ms)
{
  uint32_t elapsed;
  uint32_t half_cycle;
  uint32_t position;
  uint32_t shaped;
  if (current_breath_state.active != 0U)
  {
    elapsed = (now_ms - current_breath_state.start_ms) % current_breath_state.cycle_ms;
    half_cycle = current_breath_state.cycle_ms / 2U;
    position = (elapsed <= half_cycle) ?
               ((elapsed * 1000U) / half_cycle) :
               (((current_breath_state.cycle_ms - elapsed) * 1000U) / half_cycle);
    if (position > 1000U) position = 1000U;
    shaped = analog_smoothstep(position);
    current_output_ua = (uint16_t)(current_breath_state.minimum_ua +
        (((uint32_t)(current_breath_state.maximum_ua - current_breath_state.minimum_ua) * shaped) / 1000U));
    analog_set_dac(DAC_CHANNEL_1, ((uint32_t)current_output_ua * 165U) / 1000U);
  }
}

void BSP_ANALOG_OUTPUT_AllOff(void)
{
  current_breath_state.active = 0U;
  current_output_ua = 0U;
  analog_set_dac(DAC_CHANNEL_1, 0U);
}
