#ifndef ANALOG_TEST_HAL_H
#define ANALOG_TEST_HAL_H
#include <stdint.h>
typedef struct { void *Instance; } DAC_HandleTypeDef;
typedef struct { uint32_t Pin, Mode, Pull; } GPIO_InitTypeDef;
typedef struct {
  uint32_t DAC_SampleAndHold, DAC_Trigger, DAC_OutputBuffer;
  uint32_t DAC_ConnectOnChipPeripheral, DAC_UserTrimming;
} DAC_ChannelConfTypeDef;
#define DAC1 ((void *)1)
#define GPIOA ((void *)2)
#define DAC_CHANNEL_1 1U
#define DAC_CHANNEL_2 2U
#define DAC_ALIGN_12B_R 0U
#define GPIO_MODE_ANALOG 0U
#define GPIO_NOPULL 0U
#define DAC_SAMPLEANDHOLD_DISABLE 0U
#define DAC_TRIGGER_NONE 0U
#define DAC_OUTPUTBUFFER_ENABLE 0U
#define DAC_CHIPCONNECT_DISABLE 0U
#define DAC_TRIMMING_FACTORY 0U
#define __HAL_RCC_DAC12_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
void HAL_GPIO_Init(void *port, GPIO_InitTypeDef *config);
int HAL_DAC_Init(DAC_HandleTypeDef *dac);
int HAL_DAC_ConfigChannel(DAC_HandleTypeDef *dac, DAC_ChannelConfTypeDef *config, uint32_t channel);
int HAL_DAC_Start(DAC_HandleTypeDef *dac, uint32_t channel);
int HAL_DAC_SetValue(DAC_HandleTypeDef *dac, uint32_t channel, uint32_t alignment, uint32_t value);
#endif
