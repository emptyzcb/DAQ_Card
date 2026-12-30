#ifndef RS485_UART_H
#define RS485_UART_H

#include <stdint.h>

typedef struct
{
  uint32_t rx_frames;
  uint32_t bad_frames;
  uint32_t dropped;
  uint32_t tx_frames;
} RS485_UART_Stats;

void RS485_UART_GetStats(RS485_UART_Stats *stats);

#endif
