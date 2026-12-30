#include "bsp_pulse_counter.h"
#include "board_pins.h"

/* PB13/PB14 cannot use the V1 TIM1/TIM4 external-clock configuration.
 * Each counter has a single ISR writer; the service takes uint16_t deltas. */
static volatile uint16_t edges[BSP_PULSE_COUNTER_COUNT];

int BSP_PULSE_COUNTER_Init(void)
{
  GPIO_InitTypeDef gpio = {0};
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_SYSCFG_CLK_ENABLE();
  edges[0] = edges[1] = 0U;
  gpio.Pin = BOARD_SWITCH_X1_Pin | BOARD_SWITCH_X2_Pin;
  gpio.Mode = GPIO_MODE_IT_FALLING;
  gpio.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOB, &gpio);
  __HAL_GPIO_EXTI_CLEAR_IT(gpio.Pin);
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 6U, 0U);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
  return 1;
}

void BSP_PULSE_COUNTER_HandleExti(uint16_t pin)
{
  if (pin == BOARD_SWITCH_X1_Pin) edges[0]++;
  if (pin == BOARD_SWITCH_X2_Pin) edges[1]++;
}

uint16_t BSP_PULSE_COUNTER_Read(BSP_PULSE_COUNTER_Channel channel)
{
  return ((uint32_t)channel < BSP_PULSE_COUNTER_COUNT) ? edges[channel] : 0U;
}
