#ifndef IRONLINK_WIFI_PROVISION_H
#define IRONLINK_WIFI_PROVISION_H
#include "wifi_setup.h"
#include "wifi_frame.h"
#include <stdio.h>

#define IL_CONFIG_KEY_LABEL "IronLink-Setup-v1"
#define IL_STORE_KEY_LABEL  "IronLink-Store-v1"
typedef int (*IlHmac)(const uint8_t *,unsigned,uint8_t *);
typedef struct {
    uint8_t id[3], serial[4], iv[12], body[97], tag[16];
} IlRecord;
_Static_assert(sizeof(IlRecord)==132,"record wire size");

typedef struct {
    uint8_t id[3], reason, can_store;
    uint32_t ap_ip, router_ip;
    IlSetup setup;
} IlGateway;

static inline uint32_t il_u32(const uint8_t *p) {
    return ((uint32_t)il_get16(p)<<16)|il_get16(p+2);
}
static inline void il_set32(uint8_t *p,uint32_t v) {
    il_put16(p,(uint16_t)(v>>16));
    il_put16(p+2,(uint16_t)v);
}

static inline int il_ap_password(const uint8_t id[3],IlHmac hmac,char out[21])
{
    char label[32];
    uint8_t mac[32];
    int size=snprintf(label,sizeof label,"IronLink-AP-v1:%02X%02X%02X",id[0],id[1],id[2]);
    if (size<=0 || size>=(int)sizeof label || !hmac((const uint8_t*)label,(unsigned)size,mac))
        return 0;
    for (unsigned i=0;i<10;++i) snprintf(out+2*i,3,"%02x",mac[i]);
    memset(mac,0,sizeof mac);
    return 1;
}

/* No credentials or station name are ever included in discovery. */
static inline unsigned il_discover(const IlGateway *g,const uint8_t *req,unsigned n,uint8_t *out)
{
    if (n!=12 || memcmp(req,"ILW2",4)) return 0;
    memcpy(out,req,12);
    memcpy(out+12,g->id,3);
    out[15]=g->router_ip!=0;
    return 16;
}

/* Called after authentication. The 3-byte target ID guards against an
 * accidental handover to a different board sharing a deployment key. */
static inline unsigned il_gateway_request(IlGateway *g,const uint8_t *q,unsigned n,
                                uint8_t *out,int64_t now,
                                int (*open_profile)(const IlRecord *,IlProfile *))
{
    if (!il_valid(q,n) || q[6]!=1 || q[7]!=0x45 || n<9) return 0;
    int code=IL_ACCEPT;
    IlSetup *s=&g->setup;
    if (q[8]==2 && n==9+sizeof(IlRecord)) {
        IlRecord record;
        IlProfile profile={0};
        memcpy(&record,q+9,sizeof record);
        if (memcmp(record.id,g->id,3)) code=IL_WRONG_BOARD;
        else if (!g->can_store) code=IL_NO_STORE;
        else if (!open_profile(&record,&profile)) code=IL_BAD_PROFILE;
        else code=il_schedule(s,&profile,il_u32(record.serial),now);
        memset(&profile,0,sizeof profile);
    } else if (q[8]!=1 || n!=9) return 0;
    const IlProfile *p=il_trial(s) ? &s->pending : &s->active;
    memcpy(out,q,9);
    il_put16(out+4,56);
    uint8_t *r=out+7;
    r[2]=(uint8_t)code;
    r[3]=1;
    memcpy(r+4,g->id,3);
    r[7]=s->phase;
    r[8]=(g->router_ip?1:0)|(g->can_store?2:0);
    r[9]=g->reason;
    il_set32(r+10,s->token);
    il_set32(r+14,g->ap_ip);
    il_set32(r+18,g->router_ip);
    r[22]=p->ssid_len;
    memset(r+23,0,32);
    memcpy(r+23,p->ssid,p->ssid_len);
    return 62;
}
#endif
