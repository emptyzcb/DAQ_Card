#ifndef IRONLINK_WIFI_STORE_H
#define IRONLINK_WIFI_STORE_H
#include "wifi_provision.h"

int il_hmac256(const uint8_t *data,unsigned n,uint8_t *out);
int il_open_setup(const IlRecord *r,IlProfile *plain);
int il_store_init(const uint8_t id[3],IlProfile *defaults);
int il_store_save(const IlProfile *p);
int il_store_available(void);
#endif
