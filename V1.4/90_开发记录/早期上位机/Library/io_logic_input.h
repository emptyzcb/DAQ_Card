#ifndef IO_LOGIC_INPUT_H
#define IO_LOGIC_INPUT_H

/**
 * @file    io_logic_input.h
 * @brief   联合控制器输入条件 API（用于 if / while 条件）。
 *
 * 条件编译为字节码 TEST 指令；比较右值必须是数字常量。
 */

/**
 * @brief 读取 DI 通道电平。
 * @param channel DI 通道号（1~8）
 * @return 1 有效（低电平有效为 0），0 无效
 * 用法：if (IO_DI_Level(INPUT_1) == 1) { ... }
 */
int IO_DI_Level(int channel);

/**
 * @brief DI 通道上升沿。
 * @param channel DI 通道号（1~8）
 * @return 本 tick 出现上升沿返回非 0
 */
int IO_DI_Rising(int channel);

/**
 * @brief DI 通道下降沿。
 * @param channel DI 通道号（1~8）
 * @return 本 tick 出现下降沿返回非 0
 */
int IO_DI_Falling(int channel);

/**
 * @brief 读取外部编码模式（DI3~DI6，bit0=DI3，稳定 20ms 后认可）。
 * @return 0~15
 */
int IO_GetExternalMode(void);

/**
 * @brief 读取当前运行模式。
 * @return 0~15
 */
int IO_GetCurrentMode(void);

/**
 * @brief 读取 DI1/DI2 实时频率。
 * @param channel 频率通道（1 = DI1，2 = DI2）
 * @return 频率（Hz），0~2000
 * 用法：if (IO_Freq_Hz(INPUT_1) > 100) { ... }
 */
int IO_Freq_Hz(int channel);

/**
 * @brief 读取 DI1/DI2 鉴频档位。
 * @param channel 频率通道（1 = DI1，2 = DI2）
 * @return 档位：0=NONE 1=LOW 2=NORMAL 3=HIGH 4=OVER
 * 用法：if (IO_Freq_Class(INPUT_1) == IO_FREQ_CLASS_NORMAL) { ... }
 */
int IO_Freq_Class(int channel);

#endif /* IO_LOGIC_INPUT_H */
