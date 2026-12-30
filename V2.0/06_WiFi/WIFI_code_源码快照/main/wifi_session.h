#ifndef IRONLINK_WIFI_SESSION_H
#define IRONLINK_WIFI_SESSION_H
#include "wifi_frame.h"

#define NONCE_LEN 16
#define TAG_LEN 32
#define AUTH_FC 0x44
typedef struct {
    int fd;
    unsigned used;
    int64_t idle_limit, frame_limit, nonce_limit;
    uint8_t rx[IL_MAX], nonce[NONCE_LEN];
} Peer;

typedef struct {
    int64_t (*now)(void);
    void (*random_bytes)(void *, size_t);
    int (*hmac)(const uint8_t *, unsigned, uint8_t *);
    unsigned (*exchange)(const uint8_t *,unsigned,uint8_t *,uint32_t);
    /* Gateway settings are local to the C3 and always require a signed envelope. */
    unsigned (*gateway)(const uint8_t *,unsigned,uint8_t *);
} SessionOps;

static unsigned exception(const uint8_t *req,uint8_t *out,uint8_t error)
{
    memcpy(out,req,8); il_put16(out+4,3); out[7]|=0x80; out[8]=error;
    return 9;
}
static int sign_frame(const SessionOps *ops,uint8_t dir,const Peer *peer,const uint8_t *p,unsigned n,uint8_t *mac)
{
    uint8_t material[1+NONCE_LEN+IL_MAX];
    material[0]=dir;
    memcpy(material+1,peer->nonce,NONCE_LEN);
    memcpy(material+1+NONCE_LEN,p,n);
    return ops->hmac(material,1+NONCE_LEN+n,mac);
}
static unsigned il_request(const SessionOps *ops,Peer *peer, uint8_t *out, uint32_t gen)
{
    uint8_t *p=peer->rx;
    unsigned n=peer->used;
    if(n>IL_MAX || !il_valid(p,n)) return 0;
    if(p[6]!=1) return exception(p,out,11);
    if(il_read(p,n)) {
        unsigned got=ops->exchange(p,n,out,gen);
        return got ? got : exception(p,out,11);
    }
    if(p[7]!=AUTH_FC) return exception(p,out,1);
    if(n==9 && p[8]==0) {
        ops->random_bytes(peer->nonce,NONCE_LEN);
        peer->nonce_limit=ops->now()+5000;
        memcpy(out,p,9);
        il_put16(out+4,3+NONCE_LEN);
        memcpy(out+9,peer->nonce,NONCE_LEN);
        return 9+NONCE_LEN;
    }
    int64_t expiry=peer->nonce_limit;
    peer->nonce_limit=0; /* consume even on a failed attempt */
    if(n<11+TAG_LEN || p[8]!=1 || ops->now()>=expiry) return exception(p,out,3);
    uint8_t tag[TAG_LEN];
    if(!sign_frame(ops,0,peer,p,n-TAG_LEN,tag)) return exception(p,out,4);
    volatile uint8_t diff=0;
    for(unsigned i=0;i<TAG_LEN;i++) diff|=tag[i]^p[n-TAG_LEN+i];
    if(diff) return exception(p,out,3);
    uint8_t inner[IL_MAX],resp[IL_MAX];
    unsigned inner_len=n-TAG_LEN-2;
    memcpy(inner,p,7);
    il_put16(inner+4,inner_len-6);
    memcpy(inner+7,p+9,inner_len-7);
    unsigned got;
    if(inner[7]==0x45 && ops->gateway) {
        if(!((inner_len==9 && inner[8]==1) || (inner_len==141 && inner[8]==2)))
            return exception(p,out,3);
        got=ops->gateway(inner,inner_len,resp);
    } else {
        if(!il_control(inner,inner_len)) return exception(p,out,1);
        got=ops->exchange(inner,inner_len,resp,gen);
    }
    if(got<8 || got+2+TAG_LEN>IL_MAX) return exception(p,out,11);
    memcpy(out,p,9);
    memcpy(out+9,resp+7,got-7);
    unsigned total=got+2+TAG_LEN;
    il_put16(out+4,total-6);
    if(!sign_frame(ops,1,peer,out,total-TAG_LEN,out+total-TAG_LEN)) return exception(p,out,4);
    return total;
}

#endif
