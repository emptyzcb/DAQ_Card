#include "cellular.h"
#include "board_v2.h"
#if BOARD_V2_ENABLE_CELLULAR
#include "datahub.h"
#include "bsp_current_input.h"
#include <stdarg.h>
#include <stdio.h>

static int append(char *out, size_t cap, size_t *used, const char *format, ...)
{
  va_list args;
  int n;
  if (*used >= cap) return 0;
  va_start(args,format);
  n = vsnprintf(out + *used,cap - *used,format,args);
  va_end(args);
  if (n < 0 || (size_t)n >= cap - *used) return 0;
  *used += (size_t)n;
  return 1;
}
#define ADD(...) do { if (!append(out,size,&used,__VA_ARGS__)) return 0; } while(0)

/* No user strings or credentials. Each page carries its own validity and
 * timestamp. cursor=0 on return signifies the last page of this report. */
size_t Cell_Payload(char *out, size_t size, const char *id, const CellStatus *status,
                    uint32_t batch, uint8_t *cursor)
{
  DataHubAd7606Data ad;
  DataHubDigitalIoData io;
  DataHubRs485SensorData s;
  BSP_CurrentReading ai;
  unsigned i, j, count = 0;
  uint8_t start = *cursor;
  size_t used = 0;
  DataHub_GetAd7606(&ad);
  DataHub_GetDigitalIo(&io);
  ADD("{\"id\":\"%s\",\"batch\":%lu,\"start\":%u,\"ms\":%lu,\"csq\":%u,\"reg\":%u,"
      "\"di\":%u,\"do\":%u,\"hz\":[%lu,%lu],\"i_uA\":[",
      id,(unsigned long)batch,(unsigned)start,(unsigned long)Cell_Now(),
      (unsigned)status->csq,(unsigned)status->reg,(unsigned)io.input_mask,(unsigned)io.output_mask,
      (unsigned long)io.pulse_frequency_hz[0],(unsigned long)io.pulse_frequency_hz[1]);
  for (i=0; i<2U; ++i) {
    if (i) ADD(",");
    if (BSP_CURRENT_INPUT_Get((uint8_t)i,&ai)) ADD("%u",(unsigned)ai.ua);
    else ADD("null");
  }
  ADD("],\"rf_mV\":");
  if (ad.ad7606_ready && ad.last_read_ok && (uint32_t)(Cell_Now()-ad.timestamp_ms) <= 1000U)
    ADD("[%ld,%ld,%ld,%ld]",(long)ad.mv[0],(long)ad.mv[1],(long)ad.mv[2],(long)ad.mv[3]);
  else ADD("null");
  ADD(",\"rs485\":[");
  for (i=start; i<DATAHUB_RS485_MAX_ITEMS; ++i) {
    DataHub_GetRs485Sensor((uint8_t)i,&s);
    if (!s.configured || !s.enabled) continue;
    if (count == 4U) break;
    ADD("%s{\"i\":%u,\"sid\":%u,\"fc\":%u,\"reg\":%u,\"ms\":%lu,\"raw\":",
        count ? "," : "",i+1U,(unsigned)s.slave_addr,(unsigned)s.function,
        (unsigned)s.reg_start,(unsigned long)s.timestamp_ms);
    if (!s.last_ok || !s.quantity || s.quantity>DATAHUB_RS485_REGS_PER_ITEM) ADD("null");
    else {
      ADD("[");
      for (j=0; j<s.quantity; ++j) ADD("%s%u",j ? "," : "",(unsigned)s.values[j]);
      ADD("]");
    }
    ADD("}");
    ++count;
  }
  ADD("],\"more\":%s}",i<DATAHUB_RS485_MAX_ITEMS ? "true" : "false");
  *cursor = i<DATAHUB_RS485_MAX_ITEMS ? (uint8_t)i : 0U;
  return used;
}
#endif
