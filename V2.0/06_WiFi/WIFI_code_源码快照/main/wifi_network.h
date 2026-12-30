#ifndef IRONLINK_WIFI_NETWORK_H
#define IRONLINK_WIFI_NETWORK_H
#include "wifi_routes.h"

#define IL_DISCOVERY_PORT 39592
void il_network_start(void);
void il_network_poll(void);
IlRoute il_network_accept(uint32_t local_ip);
int il_network_alive(IlRoute route);
unsigned il_network_setup(const uint8_t *q,unsigned n,uint8_t *out);
unsigned il_network_discovery(const uint8_t *q,unsigned n,uint8_t *out);
#endif
