#include "cellular.h"
#include "board_v2.h"
#if BOARD_V2_ENABLE_CELLULAR
#include "cell_wire.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* One task owns the AT stream. Replies may be interleaved with URCs.
 * All time limits are absolute and compare modulo 2^32. */
enum { OK_LINE, OPEN_URC, PROMPT, SEND_OK, READ_BODY };
typedef struct {
  CellStatus stat;
  CellConfig cfg;
  const char *host;
  const char *id;
  CellWire wire;
  char line[192], reply[160], json[1050];
  uint8_t packet[1152];
  uint16_t used;
  uint8_t lost, pending, socket, needs_close, generic_pdp, part, power_tried;
  uint32_t next_check, next_probe, next_send, next_ping, next_read, next_key;
  uint32_t batch, backoff, last_request;
} Modem;
static Modem m;

static int due(uint32_t deadline) { return (int32_t)(Cell_Now() - deadline) >= 0; }
static void phase(uint16_t state)
{
  m.stat.phase = state;
  Cell_Publish(&m.stat);
}
static void link_lost(uint16_t reason)
{
  m.stat.flags &= (uint16_t)~CELL_CONNECTED;
  m.lost = 1;
  m.stat.fault = reason;
}
static void uart_error(void)
{
  m.stat.rx_errors++;
  m.used = 0;
  m.stat.flags &= CELL_HAS_SERVER;
  link_lost(CELL_UART);
}
static int read_byte(uint32_t deadline)
{
  while (!due(deadline)) {
    int b = Cell_Receive();
    if (b >= 0) return b;
    if (b == -2) { uart_error(); break; }
    Cell_Wait(2);
  }
  return -1;
}

static int urc(const char *s)
{
  if (!strncmp(s, "+QIURC:", 7)) {
    if (strstr(s, "\"recv\",0")) m.pending = 1;
    if (strstr(s, "\"closed\",0")) link_lost(CELL_LOST);
    if (strstr(s, "\"pdpdeact\",1")) {
      m.stat.flags &= (uint16_t)~CELL_PDP_OK;
      link_lost(CELL_NO_DATA);
    }
    return 1;
  }
  if (!strcmp(s, "POWERED DOWN") || !strcmp(s, "RDY") || !strcmp(s, "APP RDY")) {
    m.stat.flags &= CELL_HAS_SERVER;
    m.stat.csq = m.stat.reg = 99; m.stat.sim = 0;
    link_lost(CELL_NO_AT);
    return 1;
  }
  if (!strcmp(s, "+CPIN: NOT INSERTED") || !strcmp(s, "+CPIN: NOT READY")) {
    m.stat.flags &= CELL_AT_OK | CELL_HAS_SERVER;
    m.stat.sim = 2; m.stat.csq = m.stat.reg = 99;
    link_lost(CELL_NO_SIM);
    return 1;
  }
  if (!strncmp(s, "+CEREG:", 7) && !strchr(s, ',')) {
    m.stat.reg = (uint16_t)atoi(s + 7);
    if (m.stat.reg != 1U && m.stat.reg != 5U) {
      m.stat.flags &= CELL_AT_OK | CELL_SIM_OK | CELL_HAS_SERVER;
      link_lost(m.stat.reg == 3U ? CELL_REG_DENIED : CELL_REG_WAIT);
    }
    return 1;
  }
  return 0;
}

/* Complete CRLF lines only. The '>' prompt does not include CRLF. */
static int next_line(uint32_t deadline, int prompt)
{
  while (!due(deadline)) {
    int c = read_byte(deadline);
    if (c < 0) break;
    if (prompt && c == '>' && !m.used) return 2;
    if (c == '\r' || (!m.used && c == ' ')) continue;
    if (c == '\n') {
      if (!m.used) continue;
      m.line[m.used] = 0; m.used = 0;
      return 1;
    }
    if (!c || m.used >= sizeof(m.line) - 1U) { uart_error(); break; }
    m.line[m.used++] = (char)c;
  }
  return 0;
}
static void idle_rx(uint32_t ms)
{
  uint32_t deadline = Cell_Now() + ms;
  while (!due(deadline) && next_line(deadline, 0)) (void)urc(m.line);
}

static int socket_read(uint32_t deadline)
{
  char *end;
  long count = strtol(m.line + 6, &end, 10);
  int valid = 1;
  if (end == m.line + 6 || *end || count < 0 || count > 256) { uart_error(); return 0; }
  m.pending = (count == 256);
  while (count-- > 0) {
    int b = read_byte(deadline);
    if (b < 0) { uart_error(); return 0; }
    /* Even a malformed frame is consumed in full; never parse peer bytes as AT. */
    if (valid && !Wire_Input(&m.wire, (uint8_t)b)) valid = 0;
  }
  if (!valid) link_lost(CELL_MQTT_ERROR);
  return valid;
}

/* When prefix is given, a bare OK is insufficient. A socket-open acknowledgement
 * must also be followed by a successful asynchronous result for connection 0. */
static int wait_reply(int kind, const char *prefix, uint32_t timeout)
{
  int seen = 0, ok = 0;
  uint32_t deadline = Cell_Now() + timeout;
  m.reply[0] = 0;
  while (!due(deadline)) {
    int result = next_line(deadline, kind == PROMPT);
    const char *s = m.line;
    if (!result) return 0;
    if (result == 2) return 1;
    if (urc(s)) {
      if (m.lost && kind != OK_LINE) return 0;
      continue;
    }
    if (!strncmp(s, "+CME ERROR:", 11)) {
      m.stat.detail = (uint16_t)atoi(s + 11);
      if (strstr(s, "SIM not inserted")) m.stat.detail = 10;
      else if (strstr(s, "SIM PIN required")) m.stat.detail = 11;
      else if (strstr(s, "SIM PUK required")) m.stat.detail = 12;
      return 0;
    }
    if (!strcmp(s, "ERROR") || !strcmp(s, "SEND FAIL") || !strcmp(s, "NO CARRIER")) return 0;
    if (kind == READ_BODY && !strncmp(s, "+QIRD:", 6)) {
      if (!socket_read(deadline)) return 0;
      seen = 1;
    } else if (kind == OPEN_URC && !strncmp(s, "+QIOPEN:", 8)) {
      unsigned int id, err;
      if (sscanf(s + 8, "%u,%u", &id, &err) == 2 && id == 0) {
        if (err) { m.stat.detail = (uint16_t)err; return 0; }
        seen = 1;
      }
    } else if (prefix && !strncmp(s, prefix, strlen(prefix))) {
      const char *v = s + strlen(prefix);
      while (*v == ' ') ++v;
      if ((!strcmp(prefix, "+QIACT:") || !strcmp(prefix, "+CGACT:")) &&
          strncmp(v, "1,", 2)) continue;
      if (strlen(v) >= sizeof(m.reply)) return 0;
      strcpy(m.reply, v); seen = 1;
    } else if (kind == SEND_OK && !strcmp(s, "SEND OK")) return 1;
    else if (!strcmp(s, "OK")) {
      if (kind == OK_LINE) return !prefix || seen;
      if (kind == READ_BODY) return seen;
      ok = 1;
    }
    if (kind == OPEN_URC && ok && seen) return 1;
  }
  return 0;
}
static int at(const char *command, int kind, const char *prefix, uint32_t ms)
{
  if (!Cell_Transmit((const uint8_t *)command, (uint16_t)strlen(command))) {
    uart_error(); return 0;
  }
  return wait_reply(kind, prefix, ms);
}
static int query(const char *cmd, const char *prefix)
{
  return at(cmd, OK_LINE, prefix, 2500U);
}
static int attached(void)
{
  return query("AT+CGATT?\r", "+CGATT:") && !strcmp(m.reply, "1");
}

static int context_active(void)
{
  unsigned int state;
  if (m.generic_pdp) {
    if (!query("AT+CGACT?\r", "+CGACT:")) return 0;
  } else if (!query("AT+QIACT?\r", "+QIACT:")) return 0;
  return sscanf(m.reply, "1,%u", &state) == 1 && state == 1;
}

static int data_up(void)
{
  if (!attached() && (!at("AT+CGATT=1\r", OK_LINE, NULL, 75000U) || !attached())) return 0;
  if (context_active()) return 1;
  if (!m.generic_pdp) {
    if (at("AT+QIACT=1\r", OK_LINE, NULL, 150000U) && context_active()) return 1;
    /* Some module builds only expose the 3GPP context commands. */
    m.generic_pdp = 1;
  }
  if (context_active()) return 1;
  return at("AT+CGACT=1,1\r", OK_LINE, NULL, 150000U) && context_active();
}

static int check_network(void)
{
  unsigned int rssi, mode, reg;
  m.stat.detail = 0;
  if (!(m.stat.flags & CELL_AT_OK)) {
    phase(CELL_PROBE);
    if (!at("AT\r", OK_LINE, NULL, 900U)) {
      if (due(m.next_key)) {
        phase(CELL_POWER);
        Cell_PowerKey(1); Cell_Wait(700U); Cell_PowerKey(0);
        m.next_key = Cell_Now() + 60000U;
        m.power_tried = 1;
      }
      return CELL_NO_AT;
    }
    m.lost = 0;
    m.stat.flags |= CELL_AT_OK;
    (void)query("ATE0\r", NULL);
    (void)query("AT+CMEE=1\r", NULL);
  }
  if (!(m.stat.flags & CELL_PDP_OK)) phase(CELL_SIM);
  m.stat.detail = 0;
  if (!query("AT+CPIN?\r", "+CPIN:")) {
    m.stat.flags &= CELL_AT_OK | CELL_HAS_SERVER;
    m.stat.reg = m.stat.csq = 99U;
    if (m.stat.detail == 11U || m.stat.detail == 12U) {
      m.stat.sim = m.stat.detail == 11U ? 3U : 4U;
      return CELL_PIN;
    }
    m.stat.sim = m.stat.detail == 10U ? 2U : 0U;
    if (!m.stat.detail && !query("AT\r", NULL)) return CELL_NO_AT;
    return m.stat.sim == 2 ? CELL_NO_SIM : CELL_AT_ERROR;
  }
  if (strcmp(m.reply, "READY")) {
    m.stat.flags &= CELL_AT_OK | CELL_HAS_SERVER;
    m.stat.reg = m.stat.csq = 99U;
    m.stat.sim = strstr(m.reply, "PUK") ? 4U : strstr(m.reply, "PIN") ? 3U : 2U;
    return m.stat.sim >= 3U ? CELL_PIN : CELL_NO_SIM;
  }
  m.stat.flags |= CELL_SIM_OK;
  m.stat.sim = 1;
  if (!(m.stat.flags & CELL_PDP_OK)) phase(CELL_REGISTER);
  m.stat.csq = 99U;
  if (query("AT+CSQ\r", "+CSQ:") && sscanf(m.reply, "%u,", &rssi) == 1 && rssi <= 31)
    m.stat.csq = (uint16_t)rssi;
  if (!query("AT+CEREG?\r", "+CEREG:") ||
      sscanf(m.reply, "%u,%u", &mode, &reg) != 2 || reg > 10U) {
    m.stat.reg = 99;
    m.stat.flags &= CELL_HAS_SERVER | CELL_AT_OK | CELL_SIM_OK;
    return CELL_AT_ERROR;
  }
  m.stat.reg = (uint16_t)reg;
  if (reg != 1 && reg != 5) {
    m.stat.flags &= CELL_HAS_SERVER | CELL_AT_OK | CELL_SIM_OK;
    return reg == 3 ? CELL_REG_DENIED : CELL_REG_WAIT;
  }
  m.stat.flags |= CELL_REG_OK;
  if (!(m.stat.flags & CELL_PDP_OK)) phase(CELL_ACTIVATE);
  if (!data_up()) {
    m.stat.flags &= (uint16_t)~CELL_PDP_OK;
    return CELL_NO_DATA;
  }
  m.stat.flags |= CELL_PDP_OK;
  m.stat.detail = 0;
  return CELL_OK;
}

static int pull(void)
{
  m.next_read = Cell_Now() + 5000U;
  return at("AT+QIRD=0,256\r", READ_BODY, NULL, 2500U) && !m.lost;
}
static int config_current(void)
{
  CellConfig latest;
  Cell_GetConfig(&latest);
  return latest.mode == m.cfg.mode && latest.port == m.cfg.port &&
         latest.period_s == m.cfg.period_s;
}
static int send_frame(int kind, size_t payload)
{
  char cmd[40];
  size_t n = Wire_Frame(&m.wire, kind, m.packet, sizeof(m.packet), m.json, payload);
  if (!n || m.lost || !config_current()) return 0;
  snprintf(cmd, sizeof(cmd), "AT+QISEND=0,%u\r", (unsigned)n);
  if (!at(cmd, PROMPT, NULL, 3000U)) return 0;
  if (!Cell_Transmit(m.packet, (uint16_t)n)) { uart_error(); return 0; }
  return wait_reply(SEND_OK, NULL, 15000U) && !m.lost;
}
static int handshake(int kind, uint8_t *ack)
{
  uint32_t deadline, next;
  *ack = 0;
  if (!send_frame(kind, 0)) return 0;
  deadline = Cell_Now() + 12000U;
  next = Cell_Now() + 400U;
  while (!due(deadline) && !m.lost) {
    idle_rx(20);
    if ((m.pending || due(next)) && !m.lost) {
      if (!pull()) return 0;
      if (*ack) return 1;
      next = Cell_Now() + 800U;
    }
  }
  return 0;
}
static int open_link(void)
{
  char cmd[176];
  phase(CELL_OPEN);
  /* Clear a socket left open by a warm MCU reset. An unused ID returns ERROR. */
  (void)at("AT+QICLOSE=0,2\r", OK_LINE, NULL, 12000U);
  idle_rx(40);
  if (!(m.stat.flags & CELL_PDP_OK)) return CELL_NO_DATA;
  m.lost = m.pending = 0;
  m.stat.detail = 0;
  Wire_Init(&m.wire, m.id, m.cfg.mode == CELL_MQTT);
  snprintf(cmd, sizeof(cmd), "AT+QIOPEN=1,0,\"TCP\",\"%s\",%u,0,0\r",
           m.host, (unsigned)m.cfg.port);
  m.needs_close = 1;
  if (!at(cmd, OPEN_URC, NULL, 150000U) || m.lost) return CELL_SOCKET;
  m.socket = 1;
  if (m.wire.mqtt && (!handshake(WIRE_CONNECT, &m.wire.connack) ||
                      !handshake(WIRE_SUBSCRIBE, &m.wire.suback))) return CELL_MQTT_ERROR;
  m.stat.flags |= CELL_CONNECTED;
  m.next_ping = Cell_Now() + 30000U;
  m.next_send = Cell_Now();
  m.next_read = Cell_Now() + 1000U;
  m.part = 0;
  m.stat.fault = CELL_OK;
  phase(CELL_ONLINE);
  return CELL_OK;
}
static void close_link(void)
{
  if (m.needs_close && (m.stat.flags & CELL_AT_OK))
    (void)at("AT+QICLOSE=0,2\r", OK_LINE, NULL, 12000U);
  m.socket = m.pending = m.needs_close = m.lost = m.part = 0;
  m.stat.flags &= (uint16_t)~CELL_CONNECTED;
}
static void retry(uint16_t fault)
{
  uint32_t wait = m.backoff;
  if (m.lost && m.stat.fault) fault = m.stat.fault;
  if (fault == CELL_NO_AT || fault == CELL_UART) {
    m.stat.flags &= CELL_HAS_SERVER;
    m.stat.csq = m.stat.reg = 99; m.stat.sim = 0;
    m.generic_pdp = 0;
  }
  if (fault == CELL_NO_AT) wait = m.power_tried ? 11000U : 1000U;
  else if (fault == CELL_REG_WAIT || fault == CELL_NO_SIM || fault == CELL_PIN) wait = 5000U;
  else if (m.backoff < 60000U) m.backoff = m.backoff >= 30000U ? 60000U : m.backoff * 2U;
  m.power_tried = 0;
  close_link();
  m.stat.fault = fault;
  ++m.stat.retries;
  m.next_probe = Cell_Now() + wait;
  m.next_check = m.next_probe;
  phase(CELL_RETRY);
}
static int valid_host(const char *host)
{
  size_t i;
  if (!host || !*host || strlen(host) > 120U) return 0;
  for (i = 0; host[i]; ++i) {
    char c = host[i];
    if (!(c == '.' || c == '-' || (c >= 'A' && c <= 'Z') ||
          (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) return 0;
  }
  return 1;
}
void Cell_RunInit(const char *host, const char *id)
{
  memset(&m, 0, sizeof(m));
  m.host = host; m.id = id;
  m.stat.csq = m.stat.reg = 99;
  if (valid_host(host)) m.stat.flags = CELL_HAS_SERVER;
  Cell_GetConfig(&m.cfg);
  m.backoff = 2000U;
  m.next_check = m.next_probe = Cell_Now() + 300U;
  m.next_key = Cell_Now() + 12000U;
  m.last_request = Cell_Now() - 2000U;
  phase(CELL_BOOT);
}

void Cell_Step(void)
{
  int error;
  CellConfig cfg;
  idle_rx(10);
  Cell_GetConfig(&cfg);
  if (m.cfg.mode != cfg.mode || m.cfg.port != cfg.port || m.cfg.period_s != cfg.period_s) {
    close_link(); m.cfg = cfg;
    m.next_probe = m.next_check = Cell_Now();
    m.backoff = 2000U;
  }
  if (m.lost) { retry(m.stat.fault); return; }
  if (!due(m.next_probe)) return;
  /* Keep deadlines close to 'now' even after weeks of uninterrupted service. */
  m.next_probe = Cell_Now();
  if (m.stat.flags & CELL_AT_OK) m.next_key = Cell_Now() + 12000U;
  if (due(m.next_check)) {
    error = check_network();
    if (error || m.lost) { retry((uint16_t)error); return; }
    m.stat.fault = CELL_OK;
    m.next_check = Cell_Now() + 15000U;
    phase(m.socket ? CELL_ONLINE : CELL_READY);
  }
  if (!m.cfg.mode || !(m.stat.flags & CELL_HAS_SERVER)) {
    m.stat.fault = m.cfg.mode ? CELL_NO_HOST : CELL_OK;
    m.backoff = 2000U;
    Cell_Publish(&m.stat);
    return;
  }
  /* A long PDP activation may have outlived an edit from the host. */
  if (!config_current()) return;
  if (!m.socket) {
    error = open_link();
    if (error) { retry((uint16_t)error); return; }
    m.backoff = 2000U;
  }
  if ((m.pending || due(m.next_read)) && !pull()) { retry(CELL_LOST); return; }
  if (m.wire.mqtt && due(m.next_ping)) {
    if (!handshake(WIRE_PING, &m.wire.pong)) { retry(CELL_MQTT_ERROR); return; }
    m.next_ping = Cell_Now() + 30000U;
  }
  if (m.wire.request && !m.part) {
    if ((uint32_t)(Cell_Now() - m.last_request) >= 2000U) {
      m.next_send = m.last_request = Cell_Now();
      ++m.stat.inquiries;
    }
    m.wire.request = 0;
  }
  if (due(m.next_send)) {
    size_t len;
    if (!m.part) ++m.batch;
    len = Cell_Payload(m.json, sizeof(m.json), m.id, &m.stat, m.batch, &m.part);
    if (!len || !send_frame(WIRE_DATA, len)) { retry(CELL_SEND); return; }
    if (!m.part) {
      ++m.stat.sent;
      m.next_send = Cell_Now() + 1000UL * m.cfg.period_s;
      Cell_Publish(&m.stat);
    } else m.next_send = Cell_Now() + 20U;
  }
}
#endif
