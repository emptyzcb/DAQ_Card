#ifndef IRONLINK_RS485_STORE_H
#define IRONLINK_RS485_STORE_H

#include "modbus_master.h"

/* Ten 32-byte Flash words of data followed by one commit word. The last
 * word includes the CRC of all preceding bytes, including the metadata. */
typedef struct {
  ModbusMasterPollEntry entries[MODBUS_MASTER_MAX_ITEMS];
  uint32_t magic, version, generation, count;
  uint32_t reserved[3], crc;
} Rs485Record;
typedef char Rs485RecordSizeCheck[sizeof(Rs485Record) == 352U ? 1 : -1];

/* Board port, also emulated in the host tests. Slot numbers are 0 and 1. */
const Rs485Record *RS485_FlashSlot(unsigned slot);
int RS485_FlashCommit(unsigned slot, const Rs485Record *record);

/* Load is called at startup. Save runs in the serialized Modbus service,
 * outside the scheduler critical section. Generation zero means failure. */
uint16_t RS485_StoreLoad(ModbusMasterPollEntry *entries, uint8_t *count, uint32_t *generation);
uint32_t RS485_StoreSave(const ModbusMasterPollEntry *entries, uint8_t count);
#endif
