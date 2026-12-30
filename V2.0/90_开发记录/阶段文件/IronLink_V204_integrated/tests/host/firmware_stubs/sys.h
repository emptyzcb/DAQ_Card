#pragma once
#include "main.h"
#include <stdio.h>
#include <string.h>
#include "board_v2.h"
#include "bsp_w5500.h"
#include "modbus_tcp.h"
#define APP_FIRMWARE_VERSION BOARD_FW_VERSION
#define pdMS_TO_TICKS(x) (x)
#define HAL_GetUIDw0() 1U
#define HAL_GetUIDw1() 2U
#define HAL_GetUIDw2() 3U
#define SCB_InvalidateDCache_by_Addr(p,n) ((void)0)
uint32_t HAL_GetTick(void);
void vTaskDelay(uint32_t ms);
void NVIC_SystemReset(void);
void LED_BLINK_SetInterval(uint32_t ms);
int BSP_CONSOLE_Write(const uint8_t *data, uint16_t len);
