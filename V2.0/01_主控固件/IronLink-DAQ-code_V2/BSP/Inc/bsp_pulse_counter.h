#ifndef BSP_PULSE_COUNTER_H
#define BSP_PULSE_COUNTER_H

#include <stdint.h>

typedef enum
{
  BSP_PULSE_COUNTER_X1 = 0,
  BSP_PULSE_COUNTER_X2,
  BSP_PULSE_COUNTER_COUNT
} BSP_PULSE_COUNTER_Channel;

/* 初始化X1/PB13和X2/PB14的下降沿脉冲计数器。 */
int BSP_PULSE_COUNTER_Init(void);
void BSP_PULSE_COUNTER_HandleExti(uint16_t pin);

/* 读取指定通道当前的16位计数值。 */
uint16_t BSP_PULSE_COUNTER_Read(BSP_PULSE_COUNTER_Channel channel);

#endif /* BSP_PULSE_COUNTER_H */
