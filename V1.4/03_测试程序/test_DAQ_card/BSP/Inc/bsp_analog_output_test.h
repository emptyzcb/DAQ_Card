#ifndef BSP_ANALOG_OUTPUT_TEST_H
#define BSP_ANALOG_OUTPUT_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

/* I_OUT1持续20 mA输出并同步采集AI1、AI2的闭环测试入口。 */
void BSP_ANALOG_OUTPUT_Diagnostic_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_ANALOG_OUTPUT_TEST_H */
