#ifndef DAQ_AT_TEST_H
#define DAQ_AT_TEST_H
#include <stdint.h>

/* Inspect g_4g in Keil Watch or over SWD without a USB serial cable. */
enum { STARTING, NO_REPLY, RX_ONLY, AT_PASS };
typedef struct {
    uint32_t status, probes, ok, consecutive, rx_bytes, uart_errors;
    uint32_t timeouts, errors, power_pulses, last_ok_ms;
    char last_line[96];
    char model[64];
} AtDiagnostics;
extern volatile AtDiagnostics g_4g;

void test_init(void);
void test_cycle(void);
int led_on(uint32_t ms, uint32_t status);

/* The same probe runs on the board and a simulated serial port. */
uint32_t board_ms(void);
void board_idle(void);
void board_key(int pressed);
int board_read(void);                 /* byte, -1 empty, -2 RX error */
int board_write(const char *command); /* includes CR */
void board_log(const char *tag, const char *text);
#endif
