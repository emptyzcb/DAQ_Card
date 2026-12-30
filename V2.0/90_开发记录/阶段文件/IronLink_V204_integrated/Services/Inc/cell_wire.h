#ifndef IRONLINK_CELL_WIRE_H
#define IRONLINK_CELL_WIRE_H
#include "cellular.h"
enum { WIRE_CONNECT, WIRE_SUBSCRIBE, WIRE_PING, WIRE_DATA };
typedef struct {
  char id[24], get[52], report[52];
  uint8_t mqtt, connack, suback, pong, request, discard;
  uint16_t received;
  uint8_t buf[384];
} CellWire;
void Wire_Init(CellWire *wire, const char *id, int mqtt);
size_t Wire_Frame(CellWire *wire, int kind, uint8_t *dst, size_t cap,
                  const char *payload, size_t n);
int Wire_Input(CellWire *wire, uint8_t byte);
#endif
