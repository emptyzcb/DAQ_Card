#ifndef BSP_ANALOG_OUTPUT_H
#define BSP_ANALOG_OUTPUT_H

#include <stdint.h>

/* 仅初始化 PA4 电流 DAC，上电指令为零。 */
void BSP_ANALOG_OUTPUT_Init(void);

/* 设置电流输出，单位为uA；超过20000 uA时按20000 uA限幅。 */
void BSP_ANALOG_OUTPUT_SetCurrentUa(uint16_t current_ua);

/* 兼容旧接口，V2 无电压输出。 */
void BSP_ANALOG_OUTPUT_SetVoltageMv(uint16_t voltage_mv);

/* V2 忽略旧电压呼吸指令。 */
void BSP_ANALOG_OUTPUT_StartVoltageBreath(uint16_t minimum_mv,
                                         uint16_t maximum_mv,
                                         uint16_t cycle_ms,
                                         uint32_t now_ms);

/* 启动非阻塞电流呼吸波，单位uA；重复相同参数不会重置相位。 */
void BSP_ANALOG_OUTPUT_StartCurrentBreath(uint16_t minimum_ua,
                                         uint16_t maximum_ua,
                                         uint16_t cycle_ms,
                                         uint32_t now_ms);

uint16_t BSP_ANALOG_OUTPUT_GetCurrentUa(void);

/* V2 固定返回零。 */
uint16_t BSP_ANALOG_OUTPUT_GetVoltageMv(void);

/* 由10 ms IO逻辑任务周期调用，推进正在运行的模拟输出波形。 */
void BSP_ANALOG_OUTPUT_Process(uint32_t now_ms);

/* 停止动态波形并将电流输出归零。 */
void BSP_ANALOG_OUTPUT_AllOff(void);

#endif
