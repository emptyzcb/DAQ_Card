/* gcc -std=c11 -Wall -Wextra -Werror tests/host_at.c at_test.c -o tests/check.exe */
#include "../at_test.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint32_t now, key_at;
static int down, presses, models, signal_error, no_model;
static const char *response, *rx;

uint32_t board_ms(void) { return now; }
void board_idle(void) { ++now; }
void board_key(int pressed)
{
    if (pressed) {
        assert(!down);
        ++presses;
        key_at = now;
    } else if (down) assert(now - key_at == 550U);
    down = pressed;
}
int board_read(void)
{
    if (signal_error) { signal_error=0; return -2; }
    if (!*rx) return -1;
    ++now; /* bytewise reception */
    return (unsigned char)*rx++;
}
int board_write(const char *cmd)
{
    assert(!down && !*rx);
    if (!strcmp(cmd,"AT\r")) {
        rx = response;
        if (*rx == '!') { ++rx; signal_error=1; }
    } else {
        assert(!strcmp(cmd,"AT+CGMM\r"));
        ++models;
        rx = no_model ? "\r\nERROR\r\n" : "AT+CGMM\r\nEG800Z-CN\r\nOK\r\n";
    }
    return 1;
}
void board_log(const char *tag, const char *text) { (void)tag; (void)text; }

static void start(uint32_t when)
{
    now = when;
    down = presses = models = no_model = signal_error = 0;
    rx = "\r\nOK\r\nRDY\r\n"; /* stale OK before the first probe */
    response = "";
    test_init();
}
static void cycles(int n) { while (n-- > 0) test_cycle(); }
int main(void)
{
    start(0);
    cycles(20);
    assert(presses == 1 && !down && !g_4g.ok && g_4g.status == NO_REPLY);
    puts("PASS: silent port, one 550 ms pulse only");

    response = "AT\r\r\n+CPIN: NOT INSERTED\r\nOK\r\n";
    cycles(1);
    assert(g_4g.ok == 1 && g_4g.status != AT_PASS);
    cycles(2);
    assert(g_4g.status == AT_PASS && models == 1 && !strcmp((const char*)g_4g.model,"EG800Z-CN"));
    puts("PASS: cold start, two independent OKs, no SIM, model response");

    response = "";
    cycles(1);
    assert(g_4g.status == NO_REPLY && !g_4g.consecutive);
    response = "AT\r\n";
    cycles(12);
    assert(g_4g.status == RX_ONLY && presses == 1);
    response = "\r\nOK\r\n";
    cycles(2);
    assert(g_4g.status == AT_PASS && models == 2);
    puts("PASS: loss, echo-only and recovery");

    start(0xfffffe00U);
    no_model=1;
    response = "OK\r\n";
    cycles(18);
    assert(!presses && g_4g.ok == 18 && models == 1 && g_4g.status == AT_PASS);
    puts("PASS: warm reset, timer wrap, unsupported model command");

    start(0);
    response = "\r\nERROR\r\n";
    cycles(28);
    assert(!presses && !g_4g.ok && g_4g.status == RX_ONLY);
    response = "AT\r\nNOT OK\r\n+URC: OK\r\nOK\x7F\r\n";
    cycles(3);
    response = "!OK\r\n";
    cycles(3);
    assert(g_4g.status == RX_ONLY && g_4g.uart_errors == 3 && !g_4g.ok);
    puts("PASS: ERROR, URC, noise and UART error cannot pass");
    assert(led_on(0,STARTING) && !led_on(500,STARTING));
    assert(led_on(0,NO_REPLY) && !led_on(300,NO_REPLY));
    assert(led_on(0,RX_ONLY) && led_on(300,RX_ONLY) && !led_on(600,RX_ONLY));
    assert(led_on(0,AT_PASS) && !led_on(100,AT_PASS) && led_on(200,AT_PASS));
    puts("PASS: LED patterns");
    return 0;
}
