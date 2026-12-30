#include "bsp_motion.h"
#include "board_pins.h"

/* All four motor inputs share TIM3. Servo PWM uses distinct timers so
 * changing a motor duty cannot change the 20 ms frame on the servo pins. */
static TIM_HandleTypeDef motors, servo12[2], servo34;
static uint8_t ready;
#define MOTOR_STEPS 1000U
#define MOTOR_HZ    20000U
#define SERVO_TICKS 20000U

static int pwm_init(TIM_HandleTypeDef *timer, TIM_TypeDef *instance,
                    uint32_t input_hz, uint32_t tick_hz, uint32_t period, uint8_t count)
{
  static const uint32_t channels[] = { TIM_CHANNEL_1, TIM_CHANNEL_2,
                                        TIM_CHANNEL_3, TIM_CHANNEL_4 };
  TIM_OC_InitTypeDef oc = {0};
  uint8_t i;
  if (input_hz < tick_hz || input_hz % tick_hz != 0U) return 0;
  timer->Instance = instance;
  timer->Init.Prescaler = input_hz / tick_hz - 1U;
  timer->Init.CounterMode = TIM_COUNTERMODE_UP;
  timer->Init.Period = period - 1U;
  timer->Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  timer->Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
  if (HAL_TIM_PWM_Init(timer) != HAL_OK) return 0;
  oc.OCMode = TIM_OCMODE_PWM1;
  oc.Pulse = 0U;
  oc.OCPolarity = TIM_OCPOLARITY_HIGH;
  oc.OCFastMode = TIM_OCFAST_DISABLE;
  for (i = 0U; i < count; i++)
  {
    if (HAL_TIM_PWM_ConfigChannel(timer, &oc, channels[i]) != HAL_OK) return 0;
  }
  instance->EGR = TIM_EGR_UG;
  for (i = 0U; i < count; i++)
  {
    if (HAL_TIM_PWM_Start(timer, channels[i]) != HAL_OK) return 0;
  }
  return 1;
}

static void connect_pwm(GPIO_TypeDef *port, uint16_t pins, uint32_t af)
{
  GPIO_InitTypeDef gpio = {0};
  gpio.Pin = pins;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Pull = GPIO_PULLDOWN;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  gpio.Alternate = af;
  HAL_GPIO_Init(port, &gpio);
}

int BSP_MOTION_Init(void)
{
  GPIO_InitTypeDef gpio = {0};
  uint32_t clock = HAL_RCC_GetPCLK1Freq();
  if (ready) return 1;
  /* APB1 prescaler is 2, TIMPRE is reset in this project's clock tree. */
  if (clock != HAL_RCC_GetHCLKFreq()) clock *= 2U;
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  gpio.Pin = BOARD_MOTER_A_Pin;
  gpio.Mode = GPIO_MODE_INPUT;
  gpio.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(BOARD_MOTER_A_GPIO_Port, &gpio);
  gpio.Pin = BOARD_MOTER_B_Pin;
  HAL_GPIO_Init(BOARD_MOTER_B_GPIO_Port, &gpio);
  __HAL_RCC_TIM3_CLK_ENABLE();
  __HAL_RCC_TIM5_CLK_ENABLE();
  __HAL_RCC_TIM13_CLK_ENABLE();
  __HAL_RCC_TIM14_CLK_ENABLE();

  /* Leave the initial low GPIO levels intact if any timer failed. */
  if (!pwm_init(&motors, TIM3, clock, MOTOR_HZ * MOTOR_STEPS, MOTOR_STEPS, 4U) ||
      !pwm_init(&servo12[0], TIM14, clock, 1000000U, SERVO_TICKS, 1U) ||
      !pwm_init(&servo12[1], TIM13, clock, 1000000U, SERVO_TICKS, 1U) ||
      !pwm_init(&servo34, TIM5, clock, 1000000U, SERVO_TICKS, 2U)) return 0;

  connect_pwm(GPIOB, BOARD_MOTOR1_IN1_Pin | BOARD_MOTOR1_IN2_Pin, GPIO_AF2_TIM3);
  connect_pwm(GPIOC, BOARD_MOTOR2_IN1_Pin | BOARD_MOTOR2_IN2_Pin, GPIO_AF2_TIM3);
  connect_pwm(GPIOA, BOARD_SERVO1_Pin, GPIO_AF9_TIM14);
  connect_pwm(GPIOA, BOARD_SERVO2_Pin, GPIO_AF9_TIM13);
  connect_pwm(GPIOA, BOARD_SERVO3_Pin | BOARD_SERVO4_Pin, GPIO_AF2_TIM5);
  ready = 1U;
  /* Align the three servo counters after serial HAL channel setup.
   * No test pulse is generated when the alternate functions are attached. */
  BSP_MOTION_AllOff();
  return 1;
}

int BSP_MOTION_IsReady(void)
{
  return ready;
}

void BSP_MOTION_AllOff(void)
{
  uint32_t saved;
  if (!ready) return;
  saved = __get_PRIMASK();
  __disable_irq();
  TIM3->CCR1 = TIM3->CCR2 = TIM3->CCR3 = TIM3->CCR4 = 0U;
  TIM5->CCR1 = TIM5->CCR2 = TIM13->CCR1 = TIM14->CCR1 = 0U;
  TIM3->CR1 &= ~TIM_CR1_UDIS;
  /* Latch zero now, including on stopped/aborted control programs. */
  TIM3->EGR = TIM_EGR_UG;
  TIM14->EGR = TIM_EGR_UG;
  TIM13->EGR = TIM_EGR_UG;
  TIM5->EGR = TIM_EGR_UG;
  __set_PRIMASK(saved);
}

int BSP_MOTION_SetMotor(uint8_t motor, int16_t permille)
{
  uint32_t saved;
  uint32_t forward, reverse;
  if (!ready || motor < 1U || motor > 2U || permille < -1000 || permille > 1000) return 0;
  forward = permille > 0 ? (uint32_t)permille : 0U;
  reverse = permille < 0 ? (uint32_t)(-permille) : 0U;
  /* Update both preloaded compare values at a single timer boundary. */
  saved = __get_PRIMASK();
  __disable_irq();
  TIM3->CR1 |= TIM_CR1_UDIS;
  if (motor == 1U) { TIM3->CCR1 = forward; TIM3->CCR2 = reverse; }
  else             { TIM3->CCR3 = forward; TIM3->CCR4 = reverse; }
  TIM3->CR1 &= ~TIM_CR1_UDIS;
  __set_PRIMASK(saved);
  return 1;
}

int BSP_MOTION_SetServo(uint8_t servo, uint16_t us)
{
  if (!ready || (us != 0U && (us < 1000U || us > 2000U))) return 0;
  switch (servo)
  {
    case 1U: TIM14->CCR1 = us; break;
    case 2U: TIM13->CCR1 = us; break;
    case 3U: TIM5->CCR1 = us; break;
    case 4U: TIM5->CCR2 = us; break;
    default: return 0;
  }
  return 1;
}

uint16_t BSP_MOTION_GetServoUs(uint8_t servo)
{
  if (!ready) return 0U;
  switch (servo)
  {
    case 1U: return (uint16_t)TIM14->CCR1;
    case 2U: return (uint16_t)TIM13->CCR1;
    case 3U: return (uint16_t)TIM5->CCR1;
    case 4U: return (uint16_t)TIM5->CCR2;
    default: return 0U;
  }
}

int16_t BSP_MOTION_GetMotorPermille(uint8_t motor)
{
  uint32_t saved;
  int32_t value;
  if (!ready || motor < 1U || motor > 2U) return 0;
  saved = __get_PRIMASK();
  __disable_irq();
  if (motor == 1U) value = (int32_t)TIM3->CCR1 - (int32_t)TIM3->CCR2;
  else             value = (int32_t)TIM3->CCR3 - (int32_t)TIM3->CCR4;
  __set_PRIMASK(saved);
  return (int16_t)value;
}

uint8_t BSP_MOTION_ReadAB(void)
{
  return (uint8_t)((HAL_GPIO_ReadPin(BOARD_MOTER_A_GPIO_Port, BOARD_MOTER_A_Pin) ? 1U : 0U) |
                   (HAL_GPIO_ReadPin(BOARD_MOTER_B_GPIO_Port, BOARD_MOTER_B_Pin) ? 2U : 0U));
}
