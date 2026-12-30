#include "cell_store.h"
#include "board_v2.h"
#if BOARD_V2_ENABLE_CELLULAR
#include <string.h>
#define CELL_MAGIC 0x3147544CUL
static CellRecord active;
static unsigned slot;
static CellStatus status;
static uint32_t checksum(const CellRecord *r)
{
  const uint8_t *b = (const uint8_t *)r;
  uint32_t crc = 0xFFFFFFFFUL;
  unsigned i, j;
  for (i=0; i<offsetof(CellRecord,crc); ++i) {
    crc ^= b[i];
    for (j=0; j<8; ++j) crc = (crc >> 1) ^ ((crc & 1U) ? 0xEDB88320UL : 0U);
  }
  return ~crc;
}
static int valid_config(const CellConfig *c)
{
  return c->mode <= CELL_MQTT && c->port && c->period_s >= 1U && c->period_s <= 3600U;
}
static int valid(const CellRecord *r)
{
  return r->magic == CELL_MAGIC && r->version == 1 && valid_config(&r->cfg) &&
         r->crc == checksum(r);
}
void Cell_Init(void)
{
  CellRecord a,b;
  Cell_LoadSlot(0,&a); Cell_LoadSlot(1,&b);
  memset(&status,0,sizeof(status)); status.csq = status.reg = 99;
  slot = 0;
  if (valid(&a) || valid(&b)) {
    slot = valid(&b) && (!valid(&a) || (int32_t)(b.generation - a.generation) > 0);
    active = slot ? b : a;
  } else {
    memset(&active,0,sizeof(active));
    active.cfg.port = 1883; active.cfg.period_s = 30;
  }
}
void Cell_GetConfig(CellConfig *cfg)
{
  Cell_Lock(); *cfg = active.cfg; Cell_Unlock();
}
void Cell_Publish(const CellStatus *s)
{
  Cell_Lock(); status = *s; Cell_Unlock();
}
/* Only the Ethernet worker writes flash (same serialization as IOCF and IP). */
static int save(const CellConfig *cfg)
{
  CellRecord next, check;
  unsigned target = active.magic ? 1U - slot : 0U;
  if (active.magic && !memcmp(&active.cfg,cfg,sizeof(*cfg))) return 1;
  memset(&next,0,sizeof(next));
  next.cfg = *cfg; next.magic = CELL_MAGIC; next.version = 1;
  next.generation = active.generation + 1U;
  next.crc = checksum(&next);
  if (!Cell_ProgramSlot(target,&next)) return 0;
  Cell_LoadSlot(target,&check);
  if (!valid(&check) || memcmp(&next,&check,sizeof(next))) return 0;
  Cell_Lock(); active = next; slot = target; Cell_Unlock();
  return 1;
}
int Cell_Read(uint16_t addr, uint16_t *v)
{
  if (!v || addr < 0x0290U || addr > 0x029FU) return 0;
  Cell_Lock();
  switch (addr) {
    case 0x0290: *v = 0x4C01; break;
    case 0x0291: *v = status.phase; break;
    case 0x0292: *v = (uint16_t)(status.flags | (active.magic ? CELL_SAVED : 0U)); break;
    case 0x0293: *v = status.sim; break;
    case 0x0294: *v = status.reg; break;
    case 0x0295: *v = status.csq; break;
    case 0x0296: *v = status.fault; break;
    case 0x0297: *v = status.detail; break;
    case 0x0298: *v = status.retries; break;
    case 0x0299: *v = (uint16_t)(status.sent >> 16); break;
    case 0x029A: *v = (uint16_t)status.sent; break;
    case 0x029B: *v = status.inquiries; break;
    case 0x029C: *v = status.rx_errors; break;
    case 0x029D: *v = active.cfg.mode; break;
    case 0x029E: *v = active.cfg.port; break;
    default: *v = active.cfg.period_s; break;
  }
  Cell_Unlock();
  return 1;
}
static uint16_t word(const uint8_t *p) { return (uint16_t)((p[0]<<8)|p[1]); }

uint16_t Cell_HandleSettings(const uint8_t *req, uint16_t len, uint8_t *out)
{
  CellConfig cfg;
  uint8_t result = 2;
  if (!req || !out || len < 9U || req[6] != 1U || req[7] != 0x43) return 0;
  if (len == 17U && req[8] == 1 && word(req+9) == 0x4C01) {
    cfg.mode = word(req+11); cfg.port = word(req+13); cfg.period_s = word(req+15);
    if (valid_config(&cfg)) result = save(&cfg) ? 0 : 1;
  }
  memcpy(out,req,9); out[4]=0; out[5]=4; out[9]=result;
  return 10;
}
#endif
