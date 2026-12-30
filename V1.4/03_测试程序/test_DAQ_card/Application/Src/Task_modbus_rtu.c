#include "sys.h"

void Task_modbus_rtu(void *arg)
{
  uint8_t request[RS485_UART_FRAME_MAX_SIZE];
  uint8_t response[MODBUS_RTU_MAX_ADU_SIZE];

  (void)arg;

  for (;;)
  {
    uint16_t request_length = 0U;
    int receive_result = RS485_UART_TryReceiveFrame(request,
                                                    (uint16_t)sizeof(request),
                                                    &request_length);

    if (receive_result > 0)
    {
      uint8_t debug_index;

      /* 诊断日志：收到 RS485 帧时向调试口打印帧内容（联调用，可删除）。 */
      printf("[MODBUS] RX %u bytes:", (unsigned int)request_length);
      for (debug_index = 0U; debug_index < request_length; debug_index++)
      {
        printf(" %02X", (unsigned int)request[debug_index]);
      }
      printf("\r\n");

      uint16_t response_length = MODBUS_RTU_HandleRequest(request,
                                                           request_length,
                                                           response,
                                                           (uint16_t)sizeof(response));

      /* A normal response means CRC/address/function validation succeeded. */
      RS485_UART_DiagnosticMarkFrame((response_length > 1U) &&
                                     (response[1] == request[1]));

      if (response_length > 0U)
      {
        (void)RS485_UART_Send(response, response_length, 100U);
      }
    }
    else if (receive_result < 0)
    {
      RS485_UART_DiagnosticMarkFrame(0U);
    }

    RS485_UART_DiagnosticProcess();
    vTaskDelay(pdMS_TO_TICKS(1U));
  }
}
