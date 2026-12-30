#pragma once
#include <stdint.h>
#define HAL_OK 0
#define FLASH_TYPEERASE_SECTORS 1
#define FLASH_TYPEPROGRAM_FLASHWORD 1
#define FLASH_BANK_2 2
#define FLASH_SECTOR_4 4
#define FLASH_SECTOR_5 5
#define FLASH_SECTOR_6 6
#define FLASH_SECTOR_7 7
#define FLASH_VOLTAGE_RANGE_3 3
#define __ALIGNED(n) __attribute__((aligned(n)))
typedef struct { uint32_t TypeErase, Banks, Sector, NbSectors, VoltageRange; } FLASH_EraseInitTypeDef;
int HAL_FLASH_Unlock(void);
void HAL_FLASH_Lock(void);
int HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *, uint32_t *);
int HAL_FLASH_Program(uint32_t, uint32_t, uint32_t);
