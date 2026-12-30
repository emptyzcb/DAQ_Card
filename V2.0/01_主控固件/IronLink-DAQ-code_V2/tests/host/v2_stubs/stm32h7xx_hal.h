#ifndef TEST_V2_HAL_H
#define TEST_V2_HAL_H
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { uint32_t level, outputs, af, fall, both; } GPIO_TypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
typedef enum { GPIO_PIN_RESET, GPIO_PIN_SET } GPIO_PinState;
extern GPIO_TypeDef ports[5];
#define GPIOA (&ports[0])
#define GPIOB (&ports[1])
#define GPIOC (&ports[2])
#define GPIOD (&ports[3])
#define GPIOE (&ports[4])
#define GPIO_PIN_0 (1U<<0)
#define GPIO_PIN_1 (1U<<1)
#define GPIO_PIN_2 (1U<<2)
#define GPIO_PIN_3 (1U<<3)
#define GPIO_PIN_4 (1U<<4)
#define GPIO_PIN_5 (1U<<5)
#define GPIO_PIN_6 (1U<<6)
#define GPIO_PIN_7 (1U<<7)
#define GPIO_PIN_8 (1U<<8)
#define GPIO_PIN_9 (1U<<9)
#define GPIO_PIN_10 (1U<<10)
#define GPIO_PIN_11 (1U<<11)
#define GPIO_PIN_12 (1U<<12)
#define GPIO_PIN_13 (1U<<13)
#define GPIO_PIN_14 (1U<<14)
#define GPIO_PIN_15 (1U<<15)

enum { GPIO_MODE_INPUT, GPIO_MODE_OUTPUT_PP, GPIO_MODE_AF_PP, GPIO_MODE_ANALOG,
       GPIO_MODE_IT_FALLING, GPIO_MODE_IT_RISING_FALLING };
enum { GPIO_NOPULL, GPIO_PULLUP, GPIO_PULLDOWN, GPIO_SPEED_FREQ_LOW, GPIO_SPEED_FREQ_VERY_HIGH,
       EXTI9_5_IRQn, EXTI15_10_IRQn, GPIO_AF2_TIM3, GPIO_AF2_TIM5, GPIO_AF9_TIM13, GPIO_AF9_TIM14 };
#define HAL_OK 0
#define __get_PRIMASK() 0U
#define __disable_irq() ((void)0)
#define __set_PRIMASK(x) ((void)(x))
#define __HAL_GPIO_EXTI_CLEAR_IT(p) ((void)(p))
#define HAL_NVIC_SetPriority(i,p,s) ((void)(i))
#define HAL_NVIC_EnableIRQ(i) ((void)(i))
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOC_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOD_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOE_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOH_CLK_ENABLE() ((void)0)
#define __HAL_RCC_ADC3_CLK_ENABLE() ((void)0)
#define __HAL_RCC_SYSCFG_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM3_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM5_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM13_CLK_ENABLE() ((void)0)
#define __HAL_RCC_TIM14_CLK_ENABLE() ((void)0)

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *gpio);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState value);
#define HAL_GPIO_ReadPin(p,m) (((p)->level & (m)) ? GPIO_PIN_SET : GPIO_PIN_RESET)

typedef struct { uint32_t CR1, CCR1, CCR2, CCR3, CCR4, EGR; } TIM_TypeDef;
typedef struct {
  TIM_TypeDef *Instance;
  struct { uint32_t Prescaler, CounterMode, Period, ClockDivision, AutoReloadPreload; } Init;
} TIM_HandleTypeDef;
typedef struct { uint32_t OCMode, Pulse, OCPolarity, OCFastMode; } TIM_OC_InitTypeDef;
extern TIM_TypeDef timers[4];
#define TIM3 (&timers[0])
#define TIM5 (&timers[1])
#define TIM13 (&timers[2])
#define TIM14 (&timers[3])
enum { TIM_CHANNEL_1, TIM_CHANNEL_2, TIM_CHANNEL_3, TIM_CHANNEL_4, TIM_COUNTERMODE_UP,
       TIM_CLOCKDIVISION_DIV1, TIM_AUTORELOAD_PRELOAD_ENABLE, TIM_OCMODE_PWM1, TIM_OCPOLARITY_HIGH,
       TIM_OCFAST_DISABLE, TIM_EGR_UG, TIM_CR1_UDIS };
#define HAL_RCC_GetPCLK1Freq() 60000000U
#define HAL_RCC_GetHCLKFreq() 120000000U
int HAL_TIM_PWM_Init(TIM_HandleTypeDef *timer);
#define HAL_TIM_PWM_ConfigChannel(t,o,c) ((o)->Pulse == 0U ? HAL_OK : 1)
#define HAL_TIM_PWM_Start(t,c) ((void)(c), HAL_OK)

typedef struct {
  uint32_t Instance;
  struct { uint32_t ClockPrescaler, Resolution, ScanConvMode, EOCSelection, ContinuousConvMode,
      NbrOfConversion, ExternalTrigConv, ExternalTrigConvEdge, ConversionDataManagement,
      Overrun, LeftBitShift; } Init;
} ADC_HandleTypeDef;
typedef struct { uint32_t Channel, Rank, SamplingTime, SingleDiff, OffsetNumber; } ADC_ChannelConfTypeDef;
enum { DISABLE, ADC3, ADC_CLOCK_SYNC_PCLK_DIV4, ADC_RESOLUTION_16B, ADC_SCAN_DISABLE,
  ADC_EOC_SINGLE_CONV, ADC_SOFTWARE_START, ADC_EXTERNALTRIGCONVEDGE_NONE, ADC_CONVERSIONDATA_DR,
  ADC_OVR_DATA_OVERWRITTEN, ADC_LEFTBITSHIFT_NONE, ADC_REGULAR_RANK_1, ADC_SAMPLETIME_387CYCLES_5,
  ADC_SINGLE_ENDED, ADC_OFFSET_NONE, SYSCFG_SWITCH_PC2, SYSCFG_SWITCH_PC2_OPEN };
#define ADC_CHANNEL_0 0U
#define ADC_CHANNEL_11 11U
extern uint32_t tick, adc_channel, fail_channel;
#define HAL_GetTick() tick
#define HAL_SYSCFG_AnalogSwitchConfig(p,s) assert((p)==SYSCFG_SWITCH_PC2 && (s)==SYSCFG_SWITCH_PC2_OPEN)
#define HAL_ADC_Init(a) ((a)->Instance==ADC3 ? HAL_OK : 1)
#define HAL_ADCEx_Calibration_Start(a,b,c) HAL_OK
#define HAL_ADC_ConfigChannel(a,c) (adc_channel=(c)->Channel, HAL_OK)
#define HAL_ADC_Start(a) HAL_OK
#define HAL_ADC_PollForConversion(a,t) ((adc_channel == fail_channel) ? 1 : HAL_OK)
#define HAL_ADC_GetValue(a) ((adc_channel == 0U) ? 12313U : ((adc_channel == 11U) ? 61563U : 0U))
#define HAL_ADC_Stop(a) HAL_OK
#define HAL_ADC_DeInit(a) HAL_OK
#endif
