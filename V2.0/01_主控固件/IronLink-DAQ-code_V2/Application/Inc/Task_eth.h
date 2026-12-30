#ifndef TASK_ETH_H
#define TASK_ETH_H

#include <stdint.h>

void AppTask_Eth(void *argument);
uint16_t AppTask_HandleTcpAdu(const uint8_t *request, uint16_t length,
                              uint8_t *reply, uint16_t capacity);

#endif /* TASK_ETH_H */
