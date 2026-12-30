#include "bsp_current_input.h"
#include "board_pins.h"

#define SAMPLE_MS 10U
#define RETRY_MS 1000U
#define STALE_MS 500U

static ADC_HandleTypeDef adc;
static BSP_CurrentReading samples[2];
static uint32_t sample_tick;
static uint8_t valid;
static uint8_t initialized;
static uint8_t attempted;
static uint32_t last_attempt;

static int current_adc_init(void)
{
  GPIO_InitTypeDef gpio = {0};
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_RCC_ADC3_CLK_ENABLE();
  /* PC2_C is INP0 directly, not the PC2/INP12 digital pad. */
  HAL_SYSCFG_AnalogSwitchConfig(SYSCFG_SWITCH_PC2, SYSCFG_SWITCH_PC2_OPEN);
  gpio.Pin = BOARD_AI1_Pin | BOARD_AI2_Pin;
  gpio.Mode = GPIO_MODE_ANALOG;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &gpio);

  adc.Instance = ADC3;
  adc.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
  adc.Init.Resolution = ADC_RESOLUTION_16B;
  adc.Init.ScanConvMode = ADC_SCAN_DISABLE;
  adc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  adc.Init.ContinuousConvMode = DISABLE;
  adc.Init.NbrOfConversion = 1U;
  adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  adc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  adc.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
  adc.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
  adc.Init.LeftBitShift = ADC_LEFTBITSHIFT_NONE;
  if (HAL_ADC_Init(&adc) != HAL_OK) return 0;
  return HAL_ADCEx_Calibration_Start(&adc, ADC_CALIB_OFFSET_LINEARITY,
                                      ADC_SINGLE_ENDED) == HAL_OK;
}

static int current_read(uint32_t channel, BSP_CurrentReading *out)
{
  ADC_ChannelConfTypeDef cfg = {0};
  uint16_t code;
  cfg.Channel = channel;
  cfg.Rank = ADC_REGULAR_RANK_1;
  cfg.SamplingTime = ADC_SAMPLETIME_387CYCLES_5;
  cfg.SingleDiff = ADC_SINGLE_ENDED;
  cfg.OffsetNumber = ADC_OFFSET_NONE;
  if (HAL_ADC_ConfigChannel(&adc, &cfg) != HAL_OK ||
      HAL_ADC_Start(&adc) != HAL_OK) return 0;
  if (HAL_ADC_PollForConversion(&adc, 2U) != HAL_OK)
  {
    (void)HAL_ADC_Stop(&adc);
    return 0;
  }
  code = (uint16_t)HAL_ADC_GetValue(&adc);
  if (HAL_ADC_Stop(&adc) != HAL_OK) return 0;
  *out = BSP_CURRENT_INPUT_Convert(code);
  return 1;
}

void BSP_CURRENT_INPUT_Process(void)
{
  BSP_CurrentReading pair[2];
  uint32_t now = HAL_GetTick();
  uint32_t saved;
  if (attempted && (uint32_t)(now - last_attempt) < (initialized ? SAMPLE_MS : RETRY_MS)) return;
  attempted = 1U;
  last_attempt = now;
  if (!initialized) initialized = (uint8_t)current_adc_init();
  if (!initialized || !current_read(BOARD_AI1_CHANNEL, &pair[0]) ||
      !current_read(BOARD_AI2_CHANNEL, &pair[1]))
  {
    valid = 0U;
    initialized = 0U;
    (void)HAL_ADC_DeInit(&adc);
    return;
  }
  saved = __get_PRIMASK();
  __disable_irq();
  samples[0] = pair[0];
  samples[1] = pair[1];
  sample_tick = now;
  valid = 1U;
  __set_PRIMASK(saved);
}

int BSP_CURRENT_INPUT_GetPair(BSP_CurrentReading out[2])
{
  uint32_t saved;
  int ok;
  const BSP_CurrentReading empty = {0};
  if (!out) return 0;
  saved = __get_PRIMASK();
  __disable_irq();
  ok = valid && (uint32_t)(HAL_GetTick() - sample_tick) <= STALE_MS;
  out[0] = ok ? samples[0] : empty;
  out[1] = ok ? samples[1] : empty;
  __set_PRIMASK(saved);
  return ok;
}

int BSP_CURRENT_INPUT_Get(uint8_t index, BSP_CurrentReading *out)
{
  BSP_CurrentReading pair[2];
  int ok;
  if (!out) return 0;
  if (index >= 2U)
  {
    const BSP_CurrentReading empty = {0};
    *out = empty;
    return 0;
  }
  ok = BSP_CURRENT_INPUT_GetPair(pair);
  *out = pair[index];
  return ok;
}
