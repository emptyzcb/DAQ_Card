/**
 * @file    bsp_pulse_counter.c
 * @brief   数字输入脉冲计数驱动（DI1 硬件计数 + DI2 软件计数）
 *
 * 硬件约束（PCB 已定型，引脚不可变更）：
 *   - DI1 = X4/PA15，具备 TIM2_CH1 输入通道，采用硬件外部计数（32 位），
 *     配合更新中断将计数扩展为 64 位，满足规格书对长期累计不溢出的要求；
 *   - DI2 = X3/PD10，无任何定时器输入通道，只能采用 EXTI 边沿中断软件计数（64 位）。
 *
 * 计数极性：光耦隔离输入电路在 24 V 有效输入时把 MCU 引脚由高拉低，
 * 因此两路均以下降沿计数，每个有效脉冲只累加一次。
 */

#include "bsp_pulse_counter.h"

#include "board_pins.h"
#include "main.h"

/* DI1：TIM2_CH1 硬件计数（PA15） */
static TIM_HandleTypeDef pulse_timer_di1;
static volatile uint32_t di1_overflow_count;   /* TIM2 更新中断次数，作为高 32 位 */

/* DI2：EXTI10 软件计数（PD10） */
static volatile uint64_t di2_count;

static uint8_t pulse_channel_valid(uint8_t channel)
{
  return (channel < BSP_PULSE_COUNTER_CHANNEL_MAX);
}

void BSP_PULSE_COUNTER_Init(void)
{
  GPIO_InitTypeDef gpio = {0};
  TIM_SlaveConfigTypeDef slave = {0};
  uint32_t now_tick;

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_RCC_TIM2_CLK_ENABLE();

  /* ---------------- DI1：PA15 = TIM2_CH1（复用功能 AF1） ---------------- */
  gpio.Pin = BOARD_SWITCH_X4_Pin;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Pull = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  gpio.Alternate = GPIO_AF1_TIM2;
  HAL_GPIO_Init(BOARD_SWITCH_X4_GPIO_Port, &gpio);

  /* TIM2 为 32 位计数器，满量程计数，仅在溢出时进入中断扩展高 32 位。 */
  pulse_timer_di1.Instance = TIM2;
  pulse_timer_di1.Init.Prescaler = 0U;
  pulse_timer_di1.Init.CounterMode = TIM_COUNTERMODE_UP;
  pulse_timer_di1.Init.Period = 0xFFFFFFFFUL;
  pulse_timer_di1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  pulse_timer_di1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&pulse_timer_di1) != HAL_OK)
  {
    Error_Handler();
  }

  /* 外部时钟模式：TI1FP1 作为计数时钟，下降沿有效，不分频、不滤波。 */
  slave.SlaveMode = TIM_SLAVEMODE_EXTERNAL1;
  slave.InputTrigger = TIM_TS_TI1FP1;
  slave.TriggerPolarity = TIM_TRIGGERPOLARITY_FALLING;
  slave.TriggerPrescaler = TIM_TRIGGERPRESCALER_DIV1;
  slave.TriggerFilter = 0U;
  if (HAL_TIM_SlaveConfigSynchro(&pulse_timer_di1, &slave) != HAL_OK)
  {
    Error_Handler();
  }

  __HAL_TIM_CLEAR_FLAG(&pulse_timer_di1, TIM_FLAG_UPDATE);
  __HAL_TIM_SET_COUNTER(&pulse_timer_di1, 0U);
  __HAL_TIM_ENABLE_IT(&pulse_timer_di1, TIM_IT_UPDATE);

  /* 中断不调用 RTOS API，优先级 6 与既有 EXTI 中断一致。 */
  HAL_NVIC_SetPriority(TIM2_IRQn, 6U, 0U);
  HAL_NVIC_EnableIRQ(TIM2_IRQn);

  if (HAL_TIM_Base_Start(&pulse_timer_di1) != HAL_OK)
  {
    Error_Handler();
  }

  /* ---------------- DI2：PD10 = EXTI10 软件计数 ---------------- */
  gpio.Pin = BOARD_SWITCH_X3_Pin;
  gpio.Mode = GPIO_MODE_IT_FALLING;
  gpio.Pull = GPIO_PULLUP;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  gpio.Alternate = 0U;
  HAL_GPIO_Init(BOARD_SWITCH_X3_GPIO_Port, &gpio);

  __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_10);
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 6U, 0U);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

  di1_overflow_count = 0U;
  di2_count = 0U;
}

void BSP_PULSE_COUNTER_HandleTim2Irq(void)
{
  if (__HAL_TIM_GET_FLAG(&pulse_timer_di1, TIM_FLAG_UPDATE) != 0U)
  {
    __HAL_TIM_CLEAR_FLAG(&pulse_timer_di1, TIM_FLAG_UPDATE);
    di1_overflow_count++;
  }
}

void BSP_PULSE_COUNTER_HandleExtiIrq(void)
{
  if (__HAL_GPIO_EXTI_GET_IT(GPIO_PIN_10) != 0U)
  {
    __HAL_GPIO_EXTI_CLEAR_IT(GPIO_PIN_10);
    di2_count++;
  }
}

uint64_t BSP_PULSE_COUNTER_GetCount(uint8_t channel)
{
  uint64_t count;
  uint32_t primask;

  if (!pulse_channel_valid(channel))
  {
    return 0U;
  }

  if (channel == BSP_PULSE_COUNTER_CHANNEL_DI1)
  {
    /*
     * 原子读取 64 位组合值：先关中断取高 32 位和当前 CNT，再取一次高 32 位；
     * 若高 32 位在两次读取之间发生变化，重读 CNT，避免溢出边界读错。
     */
    uint32_t high_first;
    uint32_t high_second;
    uint32_t low;

    primask = __get_PRIMASK();
    __disable_irq();
    high_first = di1_overflow_count;
    low = __HAL_TIM_GET_COUNTER(&pulse_timer_di1);
    high_second = di1_overflow_count;
    if (high_first != high_second)
    {
      low = __HAL_TIM_GET_COUNTER(&pulse_timer_di1);
    }
    __set_PRIMASK(primask);

    count = (((uint64_t)high_second) << 32U) | low;
  }
  else
  {
    primask = __get_PRIMASK();
    __disable_irq();
    count = di2_count;
    __set_PRIMASK(primask);
  }

  return count;
}
