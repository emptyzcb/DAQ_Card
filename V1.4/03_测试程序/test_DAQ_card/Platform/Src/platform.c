#include "sys.h"

void PLATFORM_Init(void)
{
  BSP_CONSOLE_Init();
  RS485_UART_Init();
#if !APP_IO_LOGIC_VM_ONLY
  /* 联合控制器模式（APP_IO_LOGIC_VM_ONLY）：
   * AD7606、CAN、IMU/DAQ、LED 均不在联合控制范围。其中 AD7606 自测依赖
   * 芯片硬件（当前板卡未焊接），若在调度器启动前执行会长时间阻塞 BUSY 等待，
   * 导致 FreeRTOS 调度器无法启动、Modbus 从站任务无法创建，RS485 无响应。
   * 故本模式一并跳过以下模块初始化，仅保留 RS485 通信与调试串口。 */
  CAN_SERVICE_Init();
  AD7606_SERVICE_Init();
  DAQ_SERVICE_SetSensor(&BSP_IMU660RC_Driver);
  DAQ_SERVICE_Init();
  LED_BLINK_Init();
#endif /* !APP_IO_LOGIC_VM_ONLY */
}

void PLATFORM_Process(void)
{
  AD7606_SERVICE_Process();
  DAQ_SERVICE_Process();
}

void PLATFORM_ProcessLedBlink(void)
{
  LED_BLINK_Process();
}
