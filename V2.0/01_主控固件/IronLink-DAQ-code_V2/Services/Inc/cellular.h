#ifndef IRONLINK_CELLULAR_H
#define IRONLINK_CELLULAR_H
#include <stdint.h>
#include <stddef.h>

/* Empty by design. No board Ethernet defaults, addresses or public brokers. */
#ifndef CELL_SERVER
#define CELL_SERVER ""
#endif

typedef struct { uint16_t mode, port, period_s; } CellConfig;
enum { CELL_MONITOR, CELL_TCP, CELL_MQTT };
enum { CELL_BOOT, CELL_PROBE, CELL_POWER, CELL_SIM, CELL_REGISTER,
       CELL_ACTIVATE, CELL_READY, CELL_OPEN, CELL_ONLINE, CELL_RETRY };
enum { CELL_OK, CELL_NO_AT, CELL_NO_SIM, CELL_PIN, CELL_REG_WAIT,
       CELL_REG_DENIED, CELL_NO_DATA, CELL_NO_HOST, CELL_SOCKET,
       CELL_MQTT_ERROR, CELL_SEND, CELL_LOST, CELL_UART, CELL_AT_ERROR };
enum { CELL_AT_OK=1, CELL_SIM_OK=2, CELL_REG_OK=4, CELL_PDP_OK=8,
       CELL_CONNECTED=16, CELL_HAS_SERVER=32, CELL_SAVED=64 };
typedef struct {
  uint16_t phase, flags, sim, reg, csq, fault, detail, retries;
  uint32_t sent;
  uint16_t inquiries, rx_errors;
} CellStatus;

/* Executed on the Ethernet task only, except for initialization and the
 * atomic snapshots exchanged with the modem task. */
void Cell_Init(void);
int Cell_Read(uint16_t address, uint16_t *value);
uint16_t Cell_HandleSettings(const uint8_t *req, uint16_t len, uint8_t *out);
void Cell_GetConfig(CellConfig *cfg);
void Cell_Publish(const CellStatus *status);
void AppTask_Cell(void *arg);

/* Hardware abstraction; injected virtual time and UART in host tests. */
void Cell_RunInit(const char *host, const char *id);
void Cell_Step(void);
uint32_t Cell_Now(void);
void Cell_Wait(uint32_t ms);
int Cell_Receive(void); /* byte, -1 empty, -2 link/overflow error */
int Cell_Transmit(const uint8_t *data, uint16_t len);
void Cell_PowerKey(int pressed);
size_t Cell_Payload(char *out, size_t size, const char *id, const CellStatus *status,
                    uint32_t batch, uint8_t *cursor);
#endif
