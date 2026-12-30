#ifndef BSP_ANALOG_OUTPUT_H
#define BSP_ANALOG_OUTPUT_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file    bsp_analog_output.h
 * @brief   模拟量输出 BSP 服务（联合控制器 AO 指令硬件驱动）。
 *
 * 硬件链路：
 *   - 电压输出：DAC1_CH2(PA5, DO_U_MCU) -> LM358 同相放大(约 x3) -> 0~10V 输出
 *   - 电流输出：DAC1_CH1(PA4, DO_I_MCU) -> LM358 + SS8050 恒流 -> 0~20mA 输出
 *
 * 说明：测试工程按理想比例映射（0~10000mV / 0~20000uA 线性到 DAC 满量程），
 *       运放增益实际约 2.96（100K/51K + 1），正式工程需加入校准系数。
 */

#include <stdint.h>

/** 电压输出满量程（mV），对应规格 0~10V。 */
#define BSP_AO_VOLTAGE_MAX_MV   10000U

/** 电流输出满量程（uA），对应规格 0~20mA。 */
#define BSP_AO_CURRENT_MAX_UA   20000U

/**
 * @brief 初始化 DAC1 双通道（PA4 电流 / PA5 电压）并启动输出。
 */
void BSP_ANALOG_OUTPUT_Init(void);

/**
 * @brief 设置电压输出。
 * @param output_mv 目标电压（0~10000 mV，即 0~10V），超量程自动钳位。
 * @retval 1 成功，0 失败。
 */
int BSP_ANALOG_OUTPUT_SetVoltageMv(uint16_t output_mv);

/**
 * @brief 设置电流输出。
 * @param current_ua 目标电流（0~20000 uA，即 0~20mA），超量程自动钳位。
 * @retval 1 成功，0 失败。
 */
int BSP_ANALOG_OUTPUT_SetCurrentUa(uint16_t current_ua);

/**
 * @brief 启动电压呼吸（在上下限之间按周期线性往复）。
 * @param lo_mv     下限（0~10000 mV）
 * @param hi_mv     上限（0~10000 mV，须 >= lo_mv）
 * @param period_ms 完整周期（ms）
 * @param now_ms    当前时间戳（ms）
 */
void BSP_ANALOG_OUTPUT_StartVoltageBreath(uint16_t lo_mv, uint16_t hi_mv,
                                          uint16_t period_ms, uint32_t now_ms);

/**
 * @brief 停止电压呼吸，输出保持当前值。
 */
void BSP_ANALOG_OUTPUT_StopVoltageBreath(void);

/**
 * @brief 周期刷新回调（由 VM 每 tick 调用）：呼吸模式下按时间更新电压输出。
 * @param now_ms 当前时间戳（ms）
 */
void BSP_ANALOG_OUTPUT_Update(uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* BSP_ANALOG_OUTPUT_H */
