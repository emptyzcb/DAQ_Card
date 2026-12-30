#include "rs485_store.h"
#include <stddef.h>
#include <string.h>

#define RS_MAGIC   0x52533438UL
#define RS_VERSION 1U

static uint32_t record_crc(const Rs485Record *r)
{
  const uint8_t *p = (const uint8_t *)r;
  uint32_t crc = 0xffffffffU;
  unsigned i, bit;
  for (i = 0; i < offsetof(Rs485Record, crc); ++i) {
    crc ^= p[i];
    for (bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1U) ? 0xedb88320U : 0U);
  }
  return ~crc;
}

static int valid_entries(const ModbusMasterPollEntry *entries, uint32_t count)
{
  uint32_t i;
  if (count > MODBUS_MASTER_MAX_ITEMS) return 0;
  for (i = 0; i < count; ++i) {
    const ModbusMasterPollEntry *e = &entries[i];
    if (e->enabled > 1U || e->slave_addr == 0U || e->slave_addr > 247U ||
        (e->function != MODBUS_MASTER_FUNCTION_HOLDING &&
         e->function != MODBUS_MASTER_FUNCTION_INPUT) ||
        e->quantity == 0U || e->quantity > MODBUS_MASTER_REGS_PER_ITEM ||
        (uint32_t)e->reg_start + e->quantity > 65536U ||
        e->interval_ms < MODBUS_MASTER_MIN_INTERVAL_MS ||
        e->interval_ms > MODBUS_MASTER_MAX_INTERVAL_MS ||
        (e->reserved & 0x80U) || (e->reserved & 0x0fU) > 7U ||
        ((e->reserved >> 4) & 3U) > 2U) return 0;
  }
  return 1;
}

static int valid_record(const Rs485Record *r)
{
  return r->magic == RS_MAGIC && r->version == RS_VERSION && r->generation != 0U &&
         r->count <= MODBUS_MASTER_MAX_ITEMS && r->crc == record_crc(r) &&
         valid_entries(r->entries, r->count);
}

static const Rs485Record *latest(unsigned *next)
{
  const Rs485Record *a = RS485_FlashSlot(0U), *b = RS485_FlashSlot(1U);
  int av = valid_record(a), bv = valid_record(b);
  if (av && (!bv || (int32_t)(a->generation - b->generation) >= 0)) {
    *next = 1U;
    return a;
  }
  *next = 0U;
  return bv ? b : NULL;
}

uint16_t RS485_StoreLoad(ModbusMasterPollEntry *entries, uint8_t *count, uint32_t *generation)
{
  unsigned next;
  const Rs485Record *r = latest(&next);
  *count = 0U;
  *generation = 0U;
  memset(entries, 0, sizeof(r->entries));
  if (r == NULL) {
    return RS485_FlashSlot(0)->magic == 0xffffffffU && RS485_FlashSlot(1)->magic == 0xffffffffU
           ? MODBUS_RS485_EMPTY : MODBUS_RS485_DAMAGED;
  }
  *count = (uint8_t)r->count;
  *generation = r->generation;
  memcpy(entries, r->entries, r->count * sizeof(entries[0]));
  return MODBUS_RS485_SAVED;
}

uint32_t RS485_StoreSave(const ModbusMasterPollEntry *entries, uint8_t count)
{
  /* Keep the image off the Ethernet task stack. Only the one dispatch
   * task invokes this function, for both wired and wireless requests. */
  static Rs485Record image;
  const Rs485Record *current, *written;
  unsigned next;
  size_t bytes = count * sizeof(entries[0]);
  if (!valid_entries(entries, count)) return 0U;
  current = latest(&next);
  if (current && current->count == count && !memcmp(current->entries, entries, bytes))
    return current->generation;

  memset(&image, 0, sizeof(image));
  memcpy(image.entries, entries, bytes);
  image.magic = RS_MAGIC;
  image.version = RS_VERSION;
  image.generation = current ? current->generation + 1U : 1U;
  if (!image.generation) image.generation = 1U;
  image.count = count;
  image.crc = record_crc(&image);
  if (!RS485_FlashCommit(next, &image)) return 0U;
  written = RS485_FlashSlot(next);
  if (!valid_record(written) || memcmp(written, &image, sizeof(image))) return 0U;
  return written->generation;
}
