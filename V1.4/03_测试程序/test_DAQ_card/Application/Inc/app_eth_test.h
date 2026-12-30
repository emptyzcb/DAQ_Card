#ifndef APP_ETH_TEST_H
#define APP_ETH_TEST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 以太网功能测试应用（测试工程专用）。
 *
 * 功能：W5500 配置为 TCP Server（静态 IP），监听端口 5000；
 *       接受 TCP 客户端接入，收到数据后原样回显（echo），
 *       并在串口打印链接状态与数据交互日志。
 *
 * 日志规则（遵循工业现场可追溯要求）：
 *   - 链接建立/断开仅在事件发生时打印一次；
 *   - 数据收发按帧打印 HEX，便于与上位机核对。
 */

/**
 * @brief 初始化以太网测试：SPI/W5500 初始化、网络配置、PHY 链接等待。
 * @return 1=初始化成功，0=失败（芯片版本异常）。
 */
uint8_t ETH_Test_Init(void);

/**
 * @brief 执行一次以太网 TCP Server 状态机处理。
 * @note  内部含阻塞式 SPI，只能在线程或主循环上下文调用。
 */
void ETH_Test_Process(void);

/**
 * @brief 运行独立以太网诊断程序，不启动 RTOS 和其他板级业务。
 * @note  本函数不返回；串口日志由 USART2 以 115200 8N1 输出。
 */
void ETH_Test_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_ETH_TEST_H */
