/**
 * @file    digital_io_service.c
 * @brief   数字输入输出服务层（规格书《IO技术参数报告》实现）
 *
 * 功能划分：
 *   - DI1/DI2：高速脉冲计数（硬件 TIM2 + EXTI 软件），100ms 窗口频率，
 *     无脉冲检测（供虚拟机无信号判定）；
 *   - DI3~DI6：四位模式编码 0~15，稳定 20ms 确认后生效；
 *   - DI7/DI8：普通开关量，5ms 消抖；
 *   - 输出：8 路（4 继电器 + 4 晶体管），统一逻辑掩码驱动。
 *
 * 引脚映射（PCB 定型，不可变更）：
 *   DI1=X4/PA15、DI2=X3/PD10、DI3=X2/PB7、DI4=X1/PE9、
 *   DI5=X8/PE8、DI6=X7/PB1、DI7=X6/PB0、DI8=X5/PC0。
 */

#include "sys.h"

typedef struct
{
  uint32_t initialized;
  uint16_t raw_mask;
  uint16_t input_mask;
  uint16_t output_mask;

  /* DI7/DI8 消抖状态机 */
  uint16_t di78_candidate;
  uint32_t di78_candidate_since_ms;
  uint16_t di78_stable;

  /* DI3~DI6 外部模式编码状态机 */
  uint8_t mode_candidate;
  uint32_t mode_candidate_since_ms;
  uint8_t ext_mode;

  /* 脉冲计数与频率窗口 */
  uint64_t pulse_count_last[2];
  uint32_t pulse_frequency_hz[2];
  uint32_t last_pulse_tick[2];
  uint32_t freq_window_start_ms;
  uint32_t scan_count;
  uint16_t status_flags;
} DIGITAL_IO_SERVICE_State;

static DIGITAL_IO_SERVICE_State digital_io_state;

static uint8_t digital_io_channel_valid(uint8_t channel)
{
  return (channel < 2U);
}

/* DI3~DI6 = 输入索引 2~5（X2/X1/X8/X7），DI3 为模式编码最低位。 */
static uint8_t digital_io_read_mode_code(uint16_t raw_mask)
{
  uint16_t bits = (uint16_t)((raw_mask >> 2U) & 0x0FU);

  return (uint8_t)bits;
}

static uint16_t digital_io_feed_debounce(uint16_t raw_mask, uint32_t now_ms)
{
  uint16_t di78_raw = (uint16_t)(raw_mask & 0x00C0U);
  uint16_t di78_next;

  if (di78_raw != digital_io_state.di78_candidate)
  {
    digital_io_state.di78_candidate = di78_raw;
    digital_io_state.di78_candidate_since_ms = now_ms;
    di78_next = digital_io_state.di78_stable;
  }
  else if ((uint32_t)(now_ms - digital_io_state.di78_candidate_since_ms) >=
           DIGITAL_IO_SERVICE_DEBOUNCE_MS)
  {
    di78_next = di78_raw;
  }
  else
  {
    di78_next = digital_io_state.di78_stable;
  }

  digital_io_state.di78_stable = di78_next;
  return di78_next;
}

static uint8_t digital_io_feed_mode_code(uint16_t raw_mask, uint32_t now_ms)
{
  uint8_t candidate = digital_io_read_mode_code(raw_mask);

  if (candidate != digital_io_state.mode_candidate)
  {
    digital_io_state.mode_candidate = candidate;
    digital_io_state.mode_candidate_since_ms = now_ms;
  }
  else if ((uint32_t)(now_ms - digital_io_state.mode_candidate_since_ms) >=
           DIGITAL_IO_SERVICE_MODE_SETTLE_MS)
  {
    digital_io_state.ext_mode = candidate;
  }

  return digital_io_state.ext_mode;
}

static void digital_io_update_frequency(uint32_t now_ms)
{
  uint32_t elapsed;

  elapsed = (uint32_t)(now_ms - digital_io_state.freq_window_start_ms);
  if (elapsed < DIGITAL_IO_SERVICE_FREQ_WINDOW_MS)
  {
    return;
  }

  for (uint8_t channel = 0U; channel < 2U; channel++)
  {
    uint64_t count = BSP_PULSE_COUNTER_GetCount(channel);
    uint64_t delta = count - digital_io_state.pulse_count_last[channel];

    /*
     * 频率 = 窗口内脉冲数 × (1000 / 窗口毫秒)。100ms 窗口得到 Hz 单位。
     * 窗口内计数不变则视为无新脉冲，频率清 0。
     */
    if (delta > 0U)
    {
      digital_io_state.pulse_frequency_hz[channel] =
          (uint32_t)(delta * (1000U / DIGITAL_IO_SERVICE_FREQ_WINDOW_MS));
      digital_io_state.last_pulse_tick[channel] = now_ms;
    }
    else
    {
      digital_io_state.pulse_frequency_hz[channel] = 0U;
    }
    digital_io_state.pulse_count_last[channel] = count;
  }

  digital_io_state.freq_window_start_ms = now_ms;
}

void DIGITAL_IO_SERVICE_Init(void)
{
  uint32_t now_ms;

  BSP_DIGITAL_IO_Init();
  BSP_PULSE_COUNTER_Init();

  now_ms = HAL_GetTick();
  memset(&digital_io_state, 0, sizeof(digital_io_state));

  digital_io_state.raw_mask = BSP_DIGITAL_IO_ReadInputMask();
  digital_io_state.input_mask = digital_io_state.raw_mask;
  digital_io_state.output_mask = BSP_DIGITAL_IO_GetOutputMask();
  digital_io_state.di78_candidate = (uint16_t)(digital_io_state.raw_mask & 0x00C0U);
  digital_io_state.di78_stable = digital_io_state.di78_candidate;
  digital_io_state.di78_candidate_since_ms = now_ms;
  digital_io_state.mode_candidate = digital_io_read_mode_code(digital_io_state.raw_mask);
  digital_io_state.ext_mode = digital_io_state.mode_candidate;
  digital_io_state.mode_candidate_since_ms = now_ms;
  digital_io_state.freq_window_start_ms = now_ms;
  digital_io_state.last_pulse_tick[0] = now_ms;
  digital_io_state.last_pulse_tick[1] = now_ms;
  digital_io_state.pulse_count_last[0] = BSP_PULSE_COUNTER_GetCount(0U);
  digital_io_state.pulse_count_last[1] = BSP_PULSE_COUNTER_GetCount(1U);
  digital_io_state.initialized = 1U;
  digital_io_state.status_flags = DIGITAL_IO_SERVICE_STATUS_PULSE_OK;
}

uint16_t DIGITAL_IO_SERVICE_ReadInputs(void)
{
  uint16_t raw_mask;
  uint16_t di78_stable;
  uint32_t now_ms;

  if (digital_io_state.initialized == 0U)
  {
    return 0U;
  }

  now_ms = HAL_GetTick();
  raw_mask = BSP_DIGITAL_IO_ReadInputMask();
  digital_io_state.raw_mask = raw_mask;

  /* DI7/DI8 消抖（5ms），DI3~DI6 模式编码稳定（20ms） */
  di78_stable = digital_io_feed_debounce(raw_mask, now_ms);
  (void)digital_io_feed_mode_code(raw_mask, now_ms);

  /* 逻辑输入：bit0~5 实时电平，bit6~7 为消抖后状态 */
  digital_io_state.input_mask = (uint16_t)((raw_mask & 0x003FU) | di78_stable);

  digital_io_update_frequency(now_ms);

  digital_io_state.scan_count++;
  return digital_io_state.input_mask;
}

uint16_t DIGITAL_IO_SERVICE_ReadRawInputs(void)
{
  if (digital_io_state.initialized == 0U)
  {
    return 0U;
  }
  return BSP_DIGITAL_IO_ReadInputMask();
}

uint16_t DIGITAL_IO_SERVICE_GetInputMask(void)
{
  return digital_io_state.input_mask;
}

uint16_t DIGITAL_IO_SERVICE_GetOutputMask(void)
{
  if (digital_io_state.initialized == 0U)
  {
    return 0U;
  }
  digital_io_state.output_mask = BSP_DIGITAL_IO_GetOutputMask();
  return digital_io_state.output_mask;
}

void DIGITAL_IO_SERVICE_SetOutputMask(uint16_t active_mask)
{
  if (digital_io_state.initialized == 0U)
  {
    return;
  }
  BSP_DIGITAL_IO_SetOutputMask(active_mask);
  digital_io_state.output_mask = BSP_DIGITAL_IO_GetOutputMask();
}

void DIGITAL_IO_SERVICE_AllOutputsOff(void)
{
  DIGITAL_IO_SERVICE_SetOutputMask(0U);
}

uint64_t DIGITAL_IO_SERVICE_GetPulseCount(uint8_t channel)
{
  if (!digital_io_channel_valid(channel))
  {
    return 0U;
  }
  return BSP_PULSE_COUNTER_GetCount(channel);
}

uint32_t DIGITAL_IO_SERVICE_GetFrequencyHz(uint8_t channel)
{
  if (!digital_io_channel_valid(channel))
  {
    return 0U;
  }
  return digital_io_state.pulse_frequency_hz[channel];
}

uint32_t DIGITAL_IO_SERVICE_GetLastPulseAgeMs(uint8_t channel, uint32_t now_ms)
{
  if (!digital_io_channel_valid(channel))
  {
    return 0U;
  }
  return (uint32_t)(now_ms - digital_io_state.last_pulse_tick[channel]);
}

uint8_t DIGITAL_IO_SERVICE_GetExternalMode(void)
{
  return digital_io_state.ext_mode;
}

void DIGITAL_IO_SERVICE_GetSnapshot(DIGITAL_IO_SERVICE_Snapshot *snapshot)
{
  uint32_t now_ms;
  uint16_t input_mask;

  if (snapshot == NULL)
  {
    return;
  }

  now_ms = HAL_GetTick();
  input_mask = DIGITAL_IO_SERVICE_ReadInputs();

  memset(snapshot, 0, sizeof(*snapshot));
  snapshot->seq = digital_io_state.scan_count;
  snapshot->timestamp_ms = now_ms;
  snapshot->input_mask = input_mask;
  snapshot->raw_input_mask = digital_io_state.raw_mask;
  snapshot->output_mask = DIGITAL_IO_SERVICE_GetOutputMask();
  snapshot->di78_stable = digital_io_state.di78_stable;
  snapshot->pulse_count[0] = BSP_PULSE_COUNTER_GetCount(0U);
  snapshot->pulse_count[1] = BSP_PULSE_COUNTER_GetCount(1U);
  snapshot->pulse_frequency_hz[0] = digital_io_state.pulse_frequency_hz[0];
  snapshot->pulse_frequency_hz[1] = digital_io_state.pulse_frequency_hz[1];
  snapshot->last_pulse_age_ms[0] = (uint32_t)(now_ms - digital_io_state.last_pulse_tick[0]);
  snapshot->last_pulse_age_ms[1] = (uint32_t)(now_ms - digital_io_state.last_pulse_tick[1]);
  snapshot->ext_mode = digital_io_state.ext_mode;
  snapshot->status_flags = digital_io_state.status_flags;
}
