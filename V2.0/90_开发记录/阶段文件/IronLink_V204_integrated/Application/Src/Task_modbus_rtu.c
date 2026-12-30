#include "sys.h"
#include "rs485_store.h"
#include <string.h>

/* Application is limited to bank 1. Bank 2 sectors 2..7 belong to
 * cellular, Ethernet and IOCF respectively. Only touch 0 or 1 here. */
const Rs485Record *RS485_FlashSlot(unsigned slot)
{
  return (const Rs485Record *)(slot ? 0x08120000UL : 0x08100000UL);
}

int RS485_FlashCommit(unsigned slot, const Rs485Record *record)
{
  FLASH_EraseInitTypeDef erase = {0};
  uint32_t error = 0U, address, offset;
  static uint32_t word[8] __ALIGNED(32);
  int ok;
  if (slot > 1U || !record) return 0;
  address = (uint32_t)RS485_FlashSlot(slot);
  erase.TypeErase = FLASH_TYPEERASE_SECTORS;
  erase.Banks = FLASH_BANK_2;
  erase.Sector = slot ? FLASH_SECTOR_1 : FLASH_SECTOR_0;
  erase.NbSectors = 1U;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  if (HAL_FLASH_Unlock() != HAL_OK) return 0;
  ok = HAL_FLASHEx_Erase(&erase, &error) == HAL_OK;
  /* The last Flash word commits the image. Never erase the active slot. */
  for (offset = 0U; ok && offset < sizeof(*record); offset += sizeof(word)) {
    memcpy(word, (const uint8_t *)record + offset, sizeof(word));
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD, address + offset,
                           (uint32_t)word) == HAL_OK;
  }
  HAL_FLASH_Lock();
  SCB_InvalidateDCache_by_Addr((uint32_t *)address, sizeof(*record));
  return ok;
}

/*
 * RS485 主机采集任务
 * ------------------
 * USART1 RS485 现在作为 Modbus RTU 主机，按轮询表周期读取外部传感器
 * 从机的保持寄存器（见 modbus_master.c）。本任务不再承担从机应答、
 * 上位机数据上报或 IOCF 下载——这些业务已迁移到以太网。
 *
 * 周期：10 ms。所有 UART 等待均带有限超时，单条总线故障不会
 * 阻塞其他任务。
 */

void AppTask_ModbusRtu(void *argument)
{
  (void)argument;

  MODBUS_MASTER_Init();

  for (;;)
  {
    MODBUS_MASTER_Poll(HAL_GetTick());
    vTaskDelay(pdMS_TO_TICKS(10U));
  }
}
