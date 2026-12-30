#include "cell_wire.h"
#include "board_v2.h"
#if BOARD_V2_ENABLE_CELLULAR
#include <string.h>
#include <stdio.h>

/* MQTT 3.1.1 subset on the same buffered TCP socket as plain JSON.
 * Clean session, keepalive 60 s, subscription id 1, QoS 0 both ways. */
void Wire_Init(CellWire *w, const char *id, int mqtt)
{
  memset(w, 0, sizeof(*w));
  w->mqtt = mqtt ? 1U : 0U;
  snprintf(w->id, sizeof(w->id), "%.23s", id);
  snprintf(w->get, sizeof(w->get), "ironlink/%s/get", w->id);
  snprintf(w->report, sizeof(w->report), "ironlink/%s/data", w->id);
}

size_t Wire_Frame(CellWire *w, int kind, uint8_t *dst, size_t cap,
                  const char *payload, size_t n)
{
  static const uint8_t connect[] = {0,4,'M','Q','T','T',4,2,0,60};
  const char *str;
  size_t len, pos = 0U, body;
  if (cap < 2U || n > 1200U || (n && !payload)) return 0U;
  if (!w->mqtt) {
    if (kind != WIRE_DATA || !n || cap <= n) return 0U;
    memcpy(dst, payload, n);
    dst[n] = '\n';
    return n + 1U;
  }
  if (kind == WIRE_PING) { dst[0] = 0xC0; dst[1] = 0; return 2; }
  str = kind == WIRE_CONNECT ? w->id : kind == WIRE_SUBSCRIBE ? w->get : w->report;
  len = strlen(str);
  body = 2U + len + (kind == WIRE_CONNECT ? sizeof(connect) :
                     kind == WIRE_SUBSCRIBE ? 3U : n);
  if (body + 3U > cap) return 0U;
  dst[pos++] = kind == WIRE_CONNECT ? 0x10 : kind == WIRE_SUBSCRIBE ? 0x82 : 0x30;
  if (body >= 128U) dst[pos++] = (uint8_t)(0x80U | (body & 127U));
  dst[pos++] = (uint8_t)(body >= 128U ? body >> 7 : body);
  if (kind == WIRE_CONNECT) {
    memcpy(dst + pos, connect, sizeof(connect)); pos += sizeof(connect);
  } else if (kind == WIRE_SUBSCRIBE) { dst[pos++] = 0; dst[pos++] = 1; }
  dst[pos++] = 0; dst[pos++] = (uint8_t)len;
  memcpy(dst + pos, str, len); pos += len;
  if (kind == WIRE_SUBSCRIBE) dst[pos++] = 0;
  if (kind == WIRE_DATA && n) { memcpy(dst + pos, payload, n); pos += n; }
  return pos;
}

static int parse_packet(CellWire *w, uint8_t header, const uint8_t *p, size_t n)
{
  size_t topic = strlen(w->get);
  switch (header) {
    case 0x20:
      if (w->connack || n != 2U || p[0] || p[1]) return 0;
      w->connack = 1; return 1;
    case 0x90:
      if (!w->connack || w->suback || n != 3U || p[0] || p[1] != 1 || p[2]) return 0;
      w->suback = 1; return 1;
    case 0xD0:
      if (!w->suback || n) return 0;
      w->pong = 1; return 1;
    case 0x30:
      if (w->suback && n == topic + 8U && !p[0] && p[1] == topic &&
          !memcmp(p + 2, w->get, topic) && !memcmp(p + topic + 2, "STATUS", 6))
        w->request = 1;
      return 1;
    case 0x31: return 1; /* Never answer retained requests. */
    default: return 0;
  }
}

int Wire_Input(CellWire *w, uint8_t b)
{
  size_t len, header;
  if (!w->mqtt) {
    if (b == '\n') {
      if (!w->discard && (w->received == 6U || (w->received == 7U && w->buf[6] == '\r')) &&
          !memcmp(w->buf, "STATUS", 6)) w->request = 1;
      w->received = w->discard = 0; return 1;
    }
    if (w->received < 7U) w->buf[w->received++] = b;
    else w->discard = 1;
    return 1;
  }
  if (w->received >= sizeof(w->buf)) return 0;
  w->buf[w->received++] = b;
  if (w->received < 2U) return 1;
  len = w->buf[1]; header = 2U;
  if (len >= 128U) {
    if (w->received < 3U) return 1;
    if (!w->buf[2] || w->buf[2] >= 128U) return 0;
    len = (len & 127U) + 128U * w->buf[2]; header = 3U;
  }
  if (header + len > sizeof(w->buf)) return 0;
  if (header + len > w->received) return 1;
  w->received = 0;
  return parse_packet(w, w->buf[0], w->buf + header, len);
}
#endif
