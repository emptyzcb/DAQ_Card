#ifndef BSP_PULSE_COUNTER_H
#define BSP_PULSE_COUNTER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 脉冲通道编号：0 = DI1（X4/PA15，TIM2_CH1 硬件计数），1 = DI2（X3/PD10，EXTI 软件计数） */
#define BSP_PULSE_COUNTER_CHANNEL_DI1  0U
#define BSP_PULSE_COUNTER_CHANNEL_DI2  1U
#define BSP_PULSE_COUNTER_CHANNEL_MAX  2U

/**
 * @brief 初始化脉冲计数通道。
 *
 * DI1 使用 TIM2_CH1 外部触发计数（32 位硬件计数 + 溢出中断扩展为 64 位）；
 * DI2 使用 EXTI10 边沿中断软件累加（64 位直接计数）。
 * 两路均在下降沿计数，与光耦隔离输入的有效电平一致。
 */
void BSP_PULSE_COUNTER_Init(void);

/**
 * @brief 读取指定通道累计脉冲数（64 位）。
 * @param channel 通道号，0 = DI1，1 = DI2。
 * @return 累计脉冲数；通道非法时返回 0。
 */
uint64_t BSP_PULSE_COUNTER_GetCount(uint8_t channel);

/**
 * @brief TIM2 更新中断处理入口（由 stm32h7xx_it.c 调用），用于 32 位计数器溢出扩展。
 */
void BSP_PULSE_COUNTER_HandleTim2Irq(void);

/**
 * @brief EXTI15_10 中断处理入口（由 stm32h7xx_it.c 调用），用于 DI2 软件计数。
 */
void BSP_PULSE_COUNTER_HandleExtiIrq(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_PULSE_COUNTER_H */
