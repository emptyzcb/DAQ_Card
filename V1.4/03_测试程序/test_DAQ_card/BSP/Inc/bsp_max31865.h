#ifndef BSP_MAX31865_H
#define BSP_MAX31865_H

#ifdef __cplusplus
extern "C" {
#endif

/* 独立通信测试入口：只测试MAX31865寄存器读写，不参与正式采样业务。 */
void BSP_MAX31865_Diagnostic_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_MAX31865_H */
