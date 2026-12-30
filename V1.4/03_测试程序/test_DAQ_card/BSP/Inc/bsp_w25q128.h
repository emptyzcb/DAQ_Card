#ifndef BSP_W25Q128_H
#define BSP_W25Q128_H

#ifdef __cplusplus
extern "C" {
#endif

/* W25Q128 QSPI无损通信测试入口，不擦除、不写入Flash数据区。 */
void BSP_W25Q128_Diagnostic_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_W25Q128_H */
