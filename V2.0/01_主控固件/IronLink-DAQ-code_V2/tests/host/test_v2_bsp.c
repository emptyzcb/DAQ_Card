#include <stdio.h>
#include "sys.h"
#include "gpio.h"
#include "bsp_current_input.h"
#include "bsp_motion.h"

GPIO_TypeDef ports[5];
TIM_TypeDef timers[4];
uint32_t tick, adc_channel, fail_channel = 99U;
static int fail_timer = 1;

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *gpio)
{
  if (gpio->Mode == GPIO_MODE_OUTPUT_PP) port->outputs |= gpio->Pin;
  if (gpio->Mode == GPIO_MODE_AF_PP) port->af |= gpio->Pin;
  if (gpio->Mode == GPIO_MODE_IT_FALLING) port->fall |= gpio->Pin;
  if (gpio->Mode == GPIO_MODE_IT_RISING_FALLING) port->both |= gpio->Pin;
  if (gpio->Pull == GPIO_PULLUP) port->level |= gpio->Pin;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState value)
{
  assert(port && pin);
  if (value == GPIO_PIN_SET) port->level |= pin;
  else port->level &= ~pin;
}

int HAL_TIM_PWM_Init(TIM_HandleTypeDef *timer)
{
  assert(timer->Init.Prescaler == (timer->Instance == TIM3 ? 5U : 119U));
  assert(timer->Init.Period == (timer->Instance == TIM3 ? 999U : 19999U));
  return fail_timer;
}

int main(void)
{
  BSP_CurrentReading i;
  MX_GPIO_Init();
  assert((GPIOA->level & 0x19C3U) == 0U && (GPIOA->outputs & 0x0900U) == 0x0900U);
  assert((GPIOB->level & 0x30U) == 0U && (GPIOC->level & 0x1300U) == 0U);
  assert((GPIOD->level & 0xC000U) == 0xC000U && (GPIOE->outputs & 0x8000U) == 0U);
  assert(BOARD_LED_GPIO_Port == GPIOC && BOARD_LED_Pin == GPIO_PIN_13);
  assert(!BSP_MOTION_Init() && !BSP_MOTION_IsReady() && !GPIOA->af && !GPIOB->af);
  assert(BSP_MOTION_GetMotorPermille(1)==0 && BSP_MOTION_GetServoUs(4)==0);
  fail_timer = 0;
  assert(BSP_MOTION_Init() && BSP_MOTION_IsReady());
  assert(GPIOA->af == 0xC3U && GPIOB->af == 0x30U && GPIOC->af == 0x300U);
  assert(!BSP_MOTION_SetMotor(3U, 10) && !BSP_MOTION_SetMotor(1U, -1001));
  assert(BSP_MOTION_SetMotor(1U, 375) && TIM3->CCR1 == 375U && !TIM3->CCR2);
  assert(BSP_MOTION_SetMotor(1U, -250) && TIM3->CCR2 == 250U && !TIM3->CCR1);
  assert(BSP_MOTION_SetMotor(2U, 1000) && TIM3->CCR3 == 1000U && !TIM3->CCR4);
  assert(!BSP_MOTION_SetServo(1U, 999) && !BSP_MOTION_SetServo(2U, 2001));
  for (int j=1; j<=4; ++j) assert(BSP_MOTION_SetServo(j, 1300+j));
  assert(TIM14->CCR1==1301 && TIM13->CCR1==1302 && TIM5->CCR1==1303 && TIM5->CCR2==1304);
  assert(BSP_MOTION_GetMotorPermille(1)==-250 && BSP_MOTION_GetMotorPermille(2)==1000);
  assert(BSP_MOTION_GetMotorPermille(0)==0 && BSP_MOTION_GetMotorPermille(3)==0);
  assert(!BSP_MOTION_SetServo(1, 20000));
  for (int j=1; j<=4; ++j) assert(BSP_MOTION_GetServoUs(j)==1300+j);
  assert(BSP_MOTION_GetServoUs(0)==0 && BSP_MOTION_GetServoUs(5)==0);
  assert(BSP_MOTION_SetServo(2,0) && BSP_MOTION_GetServoUs(2)==0);
  BSP_MOTION_AllOff();
  assert(!(TIM3->CCR1 | TIM3->CCR2 | TIM3->CCR3 | TIM3->CCR4 |
           TIM14->CCR1 | TIM13->CCR1 | TIM5->CCR1 | TIM5->CCR2));

  DIGITAL_IO_SERVICE_Init();
  assert(GPIOB->fall == 0x7000U && GPIOE->both == 0x300U);
  assert(!BSP_DIGITAL_IO_ReadInputMask());
  assert(!(GPIOA->level & 0x0900U) && (GPIOD->level & 0xC000U) == 0xC000U);
  /* R1/R2 are active-low, T1/T2 are active-high after the inverter. */
  for (unsigned int mask = 0; mask <= 0xFFU; ++mask)
  {
    BSP_DIGITAL_IO_SetOutputMask((uint16_t)mask);
    assert(BSP_DIGITAL_IO_GetOutputMask() == (mask & 0x33U));
    assert(!!(GPIOD->level & GPIO_PIN_15) == !(mask & 0x01U));
    assert(!!(GPIOD->level & GPIO_PIN_14) == !(mask & 0x02U));
    assert(!!(GPIOA->level & GPIO_PIN_11) == !!(mask & 0x10U));
    assert(!!(GPIOA->level & GPIO_PIN_8) == !!(mask & 0x20U));
  }
  BSP_DIGITAL_IO_AllOutputsOff();
  assert(!BSP_DIGITAL_IO_GetOutputMask());
  assert(!(GPIOA->level & 0x0900U) && (GPIOD->level & 0xC000U) == 0xC000U);
  BSP_PULSE_COUNTER_HandleExti(GPIO_PIN_13);
  BSP_PULSE_COUNTER_HandleExti(GPIO_PIN_14);
  BSP_PULSE_COUNTER_HandleExti(GPIO_PIN_13);
  GPIOB->level &= ~GPIO_PIN_15;
  for (tick=1; tick<=100; ++tick) DIGITAL_IO_SERVICE_ProcessInputs(tick);
  assert(DIGITAL_IO_SERVICE_GetExternalMode()==1U);
  assert(DIGITAL_IO_SERVICE_GetFrequencyHz(0U)==20U && DIGITAL_IO_SERVICE_GetFrequencyHz(1U)==10U);
  GPIOE->level &= ~GPIO_PIN_9;
  BSP_ENCODER_INPUT_HandleExti(GPIO_PIN_9);
  GPIOB->level &= ~GPIO_PIN_12;
  BSP_ENCODER_INPUT_HandleExti(GPIO_PIN_12);
  BSP_ENCODER_INPUT_Snapshot snap;
  BSP_ENCODER_INPUT_GetSnapshot(&snap);
  assert(snap.position==1 && snap.index_count==1 && snap.index_position==1);

  assert(!BSP_CURRENT_INPUT_Get(0, &i));
  BSP_CURRENT_INPUT_Process();
  assert(BSP_CURRENT_INPUT_Get(0,&i) && i.ua==4000U);
  assert(BSP_CURRENT_INPUT_Get(1,&i) && i.ua==20000U);
  BSP_CurrentReading pair[2];
  assert(BSP_CURRENT_INPUT_GetPair(pair) && pair[0].ua==4000U && pair[1].ua==20000U);
  assert(!BSP_CURRENT_INPUT_GetPair(NULL));
  assert(!BSP_CURRENT_INPUT_Get(2,&i) && i.ua==0);
  fail_channel=11U;
  tick+=10U;
  BSP_CURRENT_INPUT_Process();
  assert(!BSP_CURRENT_INPUT_Get(0,&i) && !i.raw);
  assert(!BSP_CURRENT_INPUT_GetPair(pair) && !pair[0].ua && !pair[1].ua);
  fail_channel=99U;
  tick+=999U;
  BSP_CURRENT_INPUT_Process();
  assert(!BSP_CURRENT_INPUT_Get(1,&i));
  ++tick;
  BSP_CURRENT_INPUT_Process();
  assert(BSP_CURRENT_INPUT_Get(1,&i) && i.ua==20000U);
  tick+=500U;
  assert(BSP_CURRENT_INPUT_GetPair(pair));
  ++tick;
  assert(!BSP_CURRENT_INPUT_GetPair(pair) && !pair[0].raw && !pair[1].raw);
  assert(!BSP_CURRENT_INPUT_Get(1,&i) && !i.ua);
  puts("PASS: V2 GPIO, PWM, ADC3, pulse, encoder, mode and fault recovery");
  return 0;
}
