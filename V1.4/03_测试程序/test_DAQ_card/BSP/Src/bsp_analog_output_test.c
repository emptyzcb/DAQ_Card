#include "bsp_analog_output_test.h"
#include "bsp_analog_output.h"

#include <stdio.h>

#include "board_pins.h"
#include "bsp_ad7606.h"
#include "bsp_console.h"
#include "bsp_led.h"
#include "stm32h7xx_hal.h"

#define ANALOG_OUTPUT_DAC_MAX_CODE     4095U
#define CURRENT_OUTPUT_MAX_UA          20000U
#define CURRENT_OUTPUT_HOLD_MS         2000U
#define CURRENT_OUTPUT_LED_PULSE_MS    100U
#define CURRENT_INPUT_SETTLE_MS        300U
#define CURRENT_INPUT_SAMPLE_COUNT     32U
#define CURRENT_INPUT_TIMEOUT_MS       10U
#define CURRENT_INPUT_EQUIVALENT_OHM   155L
#define CURRENT_INPUT_ERROR_LIMIT_UA   300L
#define CURRENT_INPUT_MATCH_LIMIT_UA   200L
#define CURRENT_INPUT_AI1_INDEX        0U
#define CURRENT_INPUT_AI2_INDEX        1U

static DAC_HandleTypeDef g_analog_output_dac;

static HAL_StatusTypeDef analog_output_dac_init(void)
{
  DAC_ChannelConfTypeDef channel = {0};

  g_analog_output_dac.Instance = DAC1;
  if (HAL_DAC_Init(&g_analog_output_dac) != HAL_OK)
  {
    return HAL_ERROR;
  }

  channel.DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
  channel.DAC_Trigger = DAC_TRIGGER_NONE;
  channel.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
  channel.DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_DISABLE;
  channel.DAC_UserTrimming = DAC_TRIMMING_FACTORY;

  if (HAL_DAC_ConfigChannel(&g_analog_output_dac, &channel,
                            DAC_CHANNEL_1) != HAL_OK)
  {
    return HAL_ERROR;
  }

  if (HAL_DAC_Start(&g_analog_output_dac, DAC_CHANNEL_1) != HAL_OK)
  {
    return HAL_ERROR;
  }

  return HAL_OK;
}

void HAL_DAC_MspInit(DAC_HandleTypeDef *hdac)
{
  GPIO_InitTypeDef gpio = {0};

  if ((hdac == NULL) || (hdac->Instance != DAC1))
  {
    return;
  }

  __HAL_RCC_DAC12_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /* PA4 = 电流输出（DAC1_CH1，DO_I_MCU），PA5 = 电压输出（DAC1_CH2，DO_U_MCU）。 */
  gpio.Pin = BOARD_DO_I_MCU_Pin | BOARD_DO_U_MCU_Pin;
  gpio.Mode = GPIO_MODE_ANALOG;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &gpio);
}

static uint32_t current_output_ua_to_code(uint32_t current_ua)
{
  if (current_ua >= CURRENT_OUTPUT_MAX_UA)
  {
    return ANALOG_OUTPUT_DAC_MAX_CODE;
  }

  /* 20 mA流过165 ohm采样电阻时对应3.3 V DAC满量程。 */
  return ((current_ua * ANALOG_OUTPUT_DAC_MAX_CODE) +
          (CURRENT_OUTPUT_MAX_UA / 2U)) / CURRENT_OUTPUT_MAX_UA;
}

static HAL_StatusTypeDef current_output_set(uint32_t current_ua,
                                            uint32_t *dac_code)
{
  uint32_t code = current_output_ua_to_code(current_ua);

  if (dac_code != NULL)
  {
    *dac_code = code;
  }

  return HAL_DAC_SetValue(&g_analog_output_dac, DAC_CHANNEL_1,
                          DAC_ALIGN_12B_R, code);
}

static int32_t current_input_raw_to_ua(int32_t average_raw)
{
  int64_t input_uv;

  /* +/-5 V量程；6.2 ohm采样电阻和INA190A1的25倍增益等效为155 V/A。 */
  input_uv = ((int64_t)average_raw * 5000000LL) / 32768LL;
  return (int32_t)(input_uv / CURRENT_INPUT_EQUIVALENT_OHM);
}

static uint32_t current_output_abs_i32(int32_t value)
{
  return (value < 0) ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
}

static int current_input_read_average(int32_t *ai1_raw, int32_t *ai2_raw,
                                      uint32_t *valid_samples)
{
  BSP_AD7606_Sample sample;
  int64_t ai1_sum = 0;
  int64_t ai2_sum = 0;
  uint32_t valid = 0U;
  uint32_t attempt;

  for (attempt = 0U;
       (attempt < (CURRENT_INPUT_SAMPLE_COUNT * 2U)) &&
       (valid < CURRENT_INPUT_SAMPLE_COUNT);
       attempt++)
  {
    if (BSP_AD7606_ReadSample(&sample, CURRENT_INPUT_TIMEOUT_MS) != 0)
    {
      ai1_sum += sample.raw[CURRENT_INPUT_AI1_INDEX];
      ai2_sum += sample.raw[CURRENT_INPUT_AI2_INDEX];
      valid++;
    }
  }

  if (valid_samples != NULL)
  {
    *valid_samples = valid;
  }
  if ((valid == 0U) || (ai1_raw == NULL) || (ai2_raw == NULL))
  {
    return 0;
  }

  *ai1_raw = (int32_t)(ai1_sum / (int64_t)valid);
  *ai2_raw = (int32_t)(ai2_sum / (int64_t)valid);
  return (valid == CURRENT_INPUT_SAMPLE_COUNT) ? 1 : 0;
}

static void current_output_report_result(uint32_t target_ua,
                                         int32_t ai1_raw,
                                         int32_t ai2_raw,
                                         uint32_t valid_samples)
{
  int32_t ai1_ua = current_input_raw_to_ua(ai1_raw);
  int32_t ai2_ua = current_input_raw_to_ua(ai2_raw);
  int32_t ai1_error_ua = ai1_ua - (int32_t)target_ua;
  int32_t ai2_error_ua = ai2_ua - (int32_t)target_ua;
  int32_t channel_difference_ua = ai1_ua - ai2_ua;
  uint32_t ai1_abs_ua = current_output_abs_i32(ai1_ua);
  uint32_t ai2_abs_ua = current_output_abs_i32(ai2_ua);
  uint32_t pass =
    (valid_samples == CURRENT_INPUT_SAMPLE_COUNT) &&
    (current_output_abs_i32(ai1_error_ua) <= CURRENT_INPUT_ERROR_LIMIT_UA) &&
    (current_output_abs_i32(ai2_error_ua) <= CURRENT_INPUT_ERROR_LIMIT_UA) &&
    (current_output_abs_i32(channel_difference_ua) <= CURRENT_INPUT_MATCH_LIMIT_UA);
  char line[256];
  int length;

  length = snprintf(
    line, sizeof(line),
    "[LOOP] SET=%lu.%03lu mA AI1=%c%lu.%03lu mA(raw=%ld err=%+lduA) "
    "AI2=%c%lu.%03lu mA(raw=%ld err=%+lduA) DIFF=%+lduA samples=%lu/%u RESULT=%s\r\n",
    (unsigned long)(target_ua / 1000U),
    (unsigned long)(target_ua % 1000U),
    (ai1_ua < 0) ? '-' : '+',
    (unsigned long)(ai1_abs_ua / 1000U),
    (unsigned long)(ai1_abs_ua % 1000U),
    (long)ai1_raw,
    (long)ai1_error_ua,
    (ai2_ua < 0) ? '-' : '+',
    (unsigned long)(ai2_abs_ua / 1000U),
    (unsigned long)(ai2_abs_ua % 1000U),
    (long)ai2_raw,
    (long)ai2_error_ua,
    (long)channel_difference_ua,
    (unsigned long)valid_samples,
    (unsigned int)CURRENT_INPUT_SAMPLE_COUNT,
    (pass != 0U) ? "PASS" : "FAIL");

  if ((length > 0) && (length < (int)sizeof(line)))
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
  }
}

void BSP_ANALOG_OUTPUT_Diagnostic_Run(void)
{
  const uint32_t target_ua = CURRENT_OUTPUT_MAX_UA;
  uint32_t cycle = 0U;
  char line[160];
  int length;

  BSP_CONSOLE_Init();
  BSP_LED_Init();
  BSP_LED_Off();
  (void)BSP_CONSOLE_Write((const uint8_t *)
    "\r\n[CURRENT-LOOP] I_OUT1 -> AI1 -> AI2 closed-loop test\r\n"
    "[CURRENT-LOOP] output: PA4/DAC1_CH1; inputs: AD7606 CH1/CH2\r\n"
    "[CURRENT-LOOP] continuous output=20mA range=+/-5V OS=16 samples=32\r\n",
    (uint16_t)(sizeof("\r\n[CURRENT-LOOP] I_OUT1 -> AI1 -> AI2 closed-loop test\r\n"
                     "[CURRENT-LOOP] output: PA4/DAC1_CH1; inputs: AD7606 CH1/CH2\r\n"
                     "[CURRENT-LOOP] continuous output=20mA range=+/-5V OS=16 samples=32\r\n") - 1U));

  if (analog_output_dac_init() != HAL_OK)
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)
      "[CURRENT-OUT] ERROR: DAC1 initialization failed\r\n",
      (uint16_t)(sizeof("[CURRENT-OUT] ERROR: DAC1 initialization failed\r\n") - 1U));
    for (;;)
    {
      BSP_LED_Toggle();
      HAL_Delay(100U);
    }
  }

  BSP_AD7606_Init(BSP_AD7606_RANGE_5V, BSP_AD7606_OS_16);

  if (current_output_set(target_ua, NULL) != HAL_OK)
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)
      "[CURRENT-OUT] ERROR: failed to set continuous 20 mA output\r\n",
      (uint16_t)(sizeof("[CURRENT-OUT] ERROR: failed to set continuous 20 mA output\r\n") - 1U));
  }

  for (;;)
  {
    uint32_t dac_code = 0U;
    int32_t ai1_raw = 0;
    int32_t ai2_raw = 0;
    uint32_t valid_samples = 0U;

    cycle++;
    if (current_output_set(target_ua, &dac_code) != HAL_OK)
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)
        "[CURRENT-OUT] ERROR: DAC write failed\r\n",
        (uint16_t)(sizeof("[CURRENT-OUT] ERROR: DAC write failed\r\n") - 1U));
      continue;
    }

    length = snprintf(line, sizeof(line),
                      "[CURRENT-OUT] cycle=%lu target=20.000mA DAC=%lu/%u\r\n",
                      (unsigned long)cycle,
                      (unsigned long)dac_code,
                      (unsigned int)ANALOG_OUTPUT_DAC_MAX_CODE);
    if ((length > 0) && (length < (int)sizeof(line)))
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
    }

    HAL_Delay(CURRENT_INPUT_SETTLE_MS);
    (void)current_input_read_average(&ai1_raw, &ai2_raw, &valid_samples);
    current_output_report_result(target_ua, ai1_raw, ai2_raw, valid_samples);

    BSP_LED_On();
    HAL_Delay(CURRENT_OUTPUT_LED_PULSE_MS);
    BSP_LED_Off();
    HAL_Delay(CURRENT_OUTPUT_HOLD_MS - CURRENT_INPUT_SETTLE_MS -
              CURRENT_OUTPUT_LED_PULSE_MS);
  }
}

/* ==================== 模拟量输出服务（联合控制器 AO 指令驱动） ==================== */

/** DAC 满量程 12 位码值。 */
#define BSP_AO_DAC_FULL_CODE      4095U

/**
 * @brief 电压呼吸状态（VM 每 tick 调 BSP_ANALOG_OUTPUT_Update 刷新）。
 */
static struct
{
  uint16_t lo_mv;
  uint16_t hi_mv;
  uint16_t period_ms;
  uint32_t start_ms;
  uint8_t  active;
} g_ao_breath;

static void analog_output_channel_config(DAC_ChannelConfTypeDef *channel)
{
  channel->DAC_SampleAndHold = DAC_SAMPLEANDHOLD_DISABLE;
  channel->DAC_Trigger = DAC_TRIGGER_NONE;
  channel->DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
  channel->DAC_ConnectOnChipPeripheral = DAC_CHIPCONNECT_DISABLE;
  channel->DAC_UserTrimming = DAC_TRIMMING_FACTORY;
}

void BSP_ANALOG_OUTPUT_Init(void)
{
  DAC_ChannelConfTypeDef channel = {0};

  g_analog_output_dac.Instance = DAC1;
  if (HAL_DAC_Init(&g_analog_output_dac) != HAL_OK)
  {
    return;
  }

  analog_output_channel_config(&channel);
  (void)HAL_DAC_ConfigChannel(&g_analog_output_dac, &channel, DAC_CHANNEL_1);
  (void)HAL_DAC_ConfigChannel(&g_analog_output_dac, &channel, DAC_CHANNEL_2);

  (void)HAL_DAC_Start(&g_analog_output_dac, DAC_CHANNEL_1);
  (void)HAL_DAC_Start(&g_analog_output_dac, DAC_CHANNEL_2);

  /* 上电默认：电压 0V、电流 0mA */
  (void)HAL_DAC_SetValue(&g_analog_output_dac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, 0U);
  (void)HAL_DAC_SetValue(&g_analog_output_dac, DAC_CHANNEL_2, DAC_ALIGN_12B_R, 0U);

  g_ao_breath.active = 0U;
}

int BSP_ANALOG_OUTPUT_SetVoltageMv(uint16_t output_mv)
{
  uint32_t code;

  if (output_mv > BSP_AO_VOLTAGE_MAX_MV)
  {
    output_mv = BSP_AO_VOLTAGE_MAX_MV;
  }

  /* 0~10000mV 线性映射到 0~4095（DAC 满量程 3.3V -> 运放 ~x3 -> 0~10V）。
   * 注：运放实际增益约 2.96（100K/51K+1），正式工程需软件校准系数。 */
  code = ((uint32_t)output_mv * BSP_AO_DAC_FULL_CODE + 5000U) / 10000U;

  if (HAL_DAC_SetValue(&g_analog_output_dac, DAC_CHANNEL_2, DAC_ALIGN_12B_R, code) != HAL_OK)
  {
    return 0;
  }
  return 1;
}

int BSP_ANALOG_OUTPUT_SetCurrentUa(uint16_t current_ua)
{
  uint32_t code;

  if (current_ua > BSP_AO_CURRENT_MAX_UA)
  {
    current_ua = BSP_AO_CURRENT_MAX_UA;
  }

  /* 0~20000uA 线性映射到 0~4095：20mA 流经 165ohm 采样电阻产生 3.3V（DAC 满量程）。 */
  code = ((uint32_t)current_ua * BSP_AO_DAC_FULL_CODE + 10000U) / 20000U;

  if (HAL_DAC_SetValue(&g_analog_output_dac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, code) != HAL_OK)
  {
    return 0;
  }
  return 1;
}

void BSP_ANALOG_OUTPUT_StartVoltageBreath(uint16_t lo_mv, uint16_t hi_mv,
                                          uint16_t period_ms, uint32_t now_ms)
{
  if (lo_mv > BSP_AO_VOLTAGE_MAX_MV) { lo_mv = BSP_AO_VOLTAGE_MAX_MV; }
  if (hi_mv > BSP_AO_VOLTAGE_MAX_MV) { hi_mv = BSP_AO_VOLTAGE_MAX_MV; }
  if (hi_mv < lo_mv)                 { hi_mv = lo_mv; }
  if (period_ms < 20U)               { period_ms = 20U; }

  g_ao_breath.lo_mv = lo_mv;
  g_ao_breath.hi_mv = hi_mv;
  g_ao_breath.period_ms = period_ms;
  g_ao_breath.start_ms = now_ms;
  g_ao_breath.active = 1U;
}

void BSP_ANALOG_OUTPUT_StopVoltageBreath(void)
{
  g_ao_breath.active = 0U;
}

void BSP_ANALOG_OUTPUT_Update(uint32_t now_ms)
{
  uint32_t phase;
  uint32_t half_period;
  uint32_t span;
  uint16_t output_mv;

  if (g_ao_breath.active == 0U)
  {
    return;
  }

  /* 三角波：前半周期上升，后半周期下降。 */
  phase = (now_ms - g_ao_breath.start_ms) % (uint32_t)g_ao_breath.period_ms;
  half_period = (uint32_t)g_ao_breath.period_ms / 2U;
  span = (uint32_t)(g_ao_breath.hi_mv - g_ao_breath.lo_mv);

  if (phase < half_period)
  {
    output_mv = (uint16_t)(g_ao_breath.lo_mv + ((span * phase) / half_period));
  }
  else
  {
    uint32_t fall_phase = phase - half_period;
    output_mv = (uint16_t)(g_ao_breath.hi_mv - ((span * fall_phase) / half_period));
  }

  (void)BSP_ANALOG_OUTPUT_SetVoltageMv(output_mv);
}
