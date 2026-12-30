#ifndef BSP_CAN_TEST_H
#define BSP_CAN_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

/* CAN1物理总线诊断入口：周期发送、接收外部帧并经调试串口输出状态。 */
void BSP_CAN_Diagnostic_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_CAN_TEST_H */
