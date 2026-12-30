#ifndef IRONLINK_CELL_STORE_H
#define IRONLINK_CELL_STORE_H
#include "cellular.h"
typedef struct {
  uint32_t magic, generation;
  CellConfig cfg;
  uint16_t version;
  uint32_t reserved[3], crc;
} CellRecord;
typedef char CellRecordSize[(sizeof(CellRecord)==32) ? 1 : -1];
void Cell_LoadSlot(unsigned slot, CellRecord *r);
int Cell_ProgramSlot(unsigned slot, const CellRecord *r);
void Cell_Lock(void);
void Cell_Unlock(void);
#endif
