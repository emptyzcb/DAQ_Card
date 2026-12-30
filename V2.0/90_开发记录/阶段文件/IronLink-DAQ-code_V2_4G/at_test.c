/* EG800Z-CN assembly check. No SIM access, network commands or NV writes. */
#include "at_test.h"
#include <string.h>

volatile AtDiagnostics g_4g;
static uint32_t start_ms;
static int power_decided;
static char line[96];
static unsigned used;
static int discard;

int led_on(uint32_t ms, uint32_t status)
{
    uint32_t t = ms % 2000U;
    if (status == AT_PASS) return ms % 200U < 100U;
    if (status == STARTING) return ms % 1000U < 500U;
    return t < 130U || (status == RX_ONLY && t >= 300U && t < 430U);
}

static void copy_text(volatile char *out, unsigned size, const char *s)
{
    while (size > 1U && *s) { *out++ = *s++; --size; }
    *out = 0;
}

/* A corrupted or truncated line must never become a valid OK. */
static int receive_line(void)
{
    int ch = board_read();
    if (ch == -1) { board_idle(); return 0; }
    if (ch < 0) {
        ++g_4g.uart_errors;
        used = 0;
        discard = 1;
        return -1;
    }
    ++g_4g.rx_bytes;
    if (ch == '\r' || ch == '\n') {
        if (discard || used == 0U) { discard = 0; used = 0; return 0; }
        line[used] = 0;
        used = 0;
        copy_text(g_4g.last_line, sizeof(g_4g.last_line), line);
        board_log("RX ", line);
        return 1;
    }
    if (ch < 32 || ch > 126 || used >= sizeof(line)-1U) discard = 1;
    if (!discard) line[used++] = (char)ch;
    return 0;
}

static void listen_ms(uint32_t ms)
{
    uint32_t then = board_ms();
    while (board_ms() - then < ms) (void)receive_line();
}

static int query(int model)
{
    const char *cmd = model ? "AT+CGMM\r" : "AT\r";
    char candidate[sizeof(g_4g.model)] = {0};
    uint32_t then;
    /* Ignore stale frames, local echo and unsolicited startup messages. */
    listen_ms(35U);
    if (used) discard = 1;
    if (!board_write(cmd)) {
        ++g_4g.uart_errors;
        board_log("ERR ", "UART4 TX timeout");
        return 0;
    }
    then = board_ms();
    board_log("TX ", model ? "AT+CGMM" : "AT");
    while (board_ms() - then < (model ? 1800U : 900U)) {
        int result = receive_line();
        if (result < 0) {
            board_log("ERR ", "UART4 RX error");
            return 0;
        }
        if (!result) continue;
        if (!strcmp(line,"OK")) {
            if (model && candidate[0])
                copy_text(g_4g.model, sizeof(g_4g.model), candidate);
            return 1;
        }
        if (!strcmp(line,"ERROR") || !strncmp(line,"+CME ERROR:",11)) {
            ++g_4g.errors;
            power_decided = 1; /* A live modem must not be toggled. */
            return 0;
        }
        if (model && strncmp(line,"AT",2) &&
            (!strncmp(line,"+CGMM:",6) || strstr(line,"EG800"))) {
            copy_text(candidate, sizeof(candidate), line);
        }
    }
    ++g_4g.timeouts;
    board_log("ERR ", "reply timeout");
    return 0;
}

void test_init(void)
{
    AtDiagnostics empty = {0};
    g_4g = empty;
    power_decided = discard = 0;
    used = 0;
    board_key(0);
    start_ms = board_ms();
    board_log("V2 4G ", "UART4 115200 8N1 | AT only | no SIM needed");
    listen_ms(300U);
}

void test_cycle(void)
{
    uint32_t before = g_4g.rx_bytes;
    uint32_t faults = g_4g.uart_errors;
    ++g_4g.probes;
    if (query(0)) {
        power_decided = 1;
        ++g_4g.ok;
        ++g_4g.consecutive;
        g_4g.last_ok_ms = board_ms();
        if (g_4g.consecutive >= 2U) {
            g_4g.status = AT_PASS;
            board_log("PASS ", "UART4 AT <-> OK");
            if (g_4g.consecutive == 2U) {
                /* Model identification is optional, never part of the pass test. */
                g_4g.model[0] = 0;
                listen_ms(100U);
                (void)query(1);
            }
        } else board_log("AT ", "first OK, confirming");
        listen_ms(1000U);
        return;
    }

    g_4g.consecutive = 0;
    if (!power_decided && board_ms() - start_ms >= 12000U) {
        /* PC12 -> Q14 -> active-low PWRKEY. Only one press per MCU boot.
           Keep the pulse between the 500 ms ON and 650 ms OFF thresholds. */
        uint32_t pressed;
        power_decided = 1;
        ++g_4g.power_pulses;
        board_log("BOOT ", "PWRKEY 550 ms, waiting for UART");
        board_key(1);
        pressed = board_ms();
        while (board_ms() - pressed < 550U) board_idle();
        board_key(0);
        listen_ms(11000U);
        return;
    }
    if (g_4g.ok || board_ms() - start_ms >= 24000U) {
        g_4g.status = (before != g_4g.rx_bytes || faults != g_4g.uart_errors)
                    ? RX_ONLY : NO_REPLY;
        board_log("FAIL ", g_4g.status == RX_ONLY ? "RX/error, no OK" : "no RX");
    }
    listen_ms(1000U);
}
