#include "sys.h"
#if BOARD_V2_ENABLE_CELLULAR
#include "cell_store.h"

/* Dedicated UART4 single producer / single consumer. No RTOS API or
 * printf in the interrupt. Never shares the USART1 RS485 queues. */
#define RX_MASK 2047U
static volatile uint16_t head, tail;
static volatile uint8_t overflow;
static uint8_t rx[RX_MASK+1U];
static char device[24];
void UART4_IRQHandler(void)
{
  uint32_t sr = UART4->ISR;
  if (sr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)) {
    UART4->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
    overflow = 1;
  }
  if (sr & USART_ISR_RXNE_RXFNE) {
    uint16_t next = (uint16_t)((head+1U) & RX_MASK);
    uint8_t b = (uint8_t)UART4->RDR;
    if (next == tail) overflow = 1;
    else { rx[head] = b; __DMB(); head = next; }
  }
}
void Cell_Lock(void) { taskENTER_CRITICAL(); }
void Cell_Unlock(void) { taskEXIT_CRITICAL(); }
int Cell_Receive(void)
{
  int b;
  if (overflow) {
    Cell_Lock(); tail=head; overflow=0; Cell_Unlock();
    return -2;
  }
  if (tail == head) return -1;
  __DMB(); b = rx[tail];
  tail = (uint16_t)((tail+1U) & RX_MASK);
  return b;
}
uint32_t Cell_Now(void) { return HAL_GetTick(); }
void Cell_Wait(uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
int Cell_Transmit(const uint8_t *data, uint16_t n)
{
  return HAL_UART_Transmit(&huart4,(uint8_t *)data,n,350U) == HAL_OK;
}
void Cell_PowerKey(int pressed)
{
  /* Q14 inverts the MCU output to the module's low-active PWRKEY. */
  HAL_GPIO_WritePin(BOARD_MODEM_KEY_GPIO_Port,BOARD_MODEM_KEY_Pin,
                    pressed ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static uint32_t cell_slot(unsigned slot)
{
  return slot ? 0x08160000UL : 0x08140000UL;
}
void Cell_LoadSlot(unsigned slot, CellRecord *r)
{
  memcpy(r,(const void *)cell_slot(slot),sizeof(*r));
}
int Cell_ProgramSlot(unsigned slot, const CellRecord *r)
{
  FLASH_EraseInitTypeDef erase = {0};
  static CellRecord word __ALIGNED(32);
  uint32_t error = 0, address = cell_slot(slot);
  int ok;
  if (slot > 1U) return 0;
  word = *r;
  erase.TypeErase = FLASH_TYPEERASE_SECTORS;
  erase.Banks = FLASH_BANK_2;
  erase.Sector = slot ? FLASH_SECTOR_3 : FLASH_SECTOR_2;
  erase.NbSectors = 1U;
  erase.VoltageRange = FLASH_VOLTAGE_RANGE_3;
  if (HAL_FLASH_Unlock() != HAL_OK) return 0;
  ok = HAL_FLASHEx_Erase(&erase,&error) == HAL_OK &&
       HAL_FLASH_Program(FLASH_TYPEPROGRAM_FLASHWORD,address,(uint32_t)&word) == HAL_OK;
  HAL_FLASH_Lock();
  SCB_InvalidateDCache_by_Addr((uint32_t *)address,32);
  return ok;
}
void AppTask_Cell(void *arg)
{
  (void)arg;
  snprintf(device,sizeof(device),"IL%08lX%08lX",
           (unsigned long)(HAL_GetUIDw0() ^ HAL_GetUIDw2()),(unsigned long)HAL_GetUIDw1());
  Cell_PowerKey(0);
  HAL_NVIC_SetPriority(UART4_IRQn,6,0);
  HAL_NVIC_EnableIRQ(UART4_IRQn);
  SET_BIT(UART4->CR1, USART_CR1_RXNEIE_RXFNEIE);
  Cell_RunInit(CELL_SERVER, device);
  for (;;) Cell_Step();
}
#endif
