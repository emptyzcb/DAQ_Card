#ifndef IRONLINK_WIFI_FRAME_H
#define IRONLINK_WIFI_FRAME_H
/* Same wire format on STM32 and C3. All multibyte fields are big endian.
 * 7E | type (0x11 request / 0x12 reply), sequence, Modbus TCP ADU,
 * CRC16-Modbus | 7E. Escape 7E/7D with 7D and xor 20. */
#include <stdint.h>
#include <string.h>
#define IL_MAX 260U
#define IL_WIRE_MAX (2U + 2U * (IL_MAX + 7U))
#define IL_REQUEST 0x11U
#define IL_REPLY 0x12U
typedef struct {
    uint16_t used;
    uint8_t active, escaped, buf[IL_MAX + 7U];
} IlParser;

static inline uint16_t il_get16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static inline void il_put16(uint8_t *p, uint16_t v) {
    p[0]=(uint8_t)(v >> 8); p[1]=(uint8_t)v;
}
static inline uint16_t il_crc(const uint8_t *p, unsigned n) {
    uint16_t c=0xffffU;
    while (n--) {
        unsigned b;
        c ^= *p++;
        for (b=0;b<8;b++) c=(uint16_t)((c >> 1) ^ ((c & 1U) ? 0xa001U : 0U));
    }
    return c;
}
static inline int il_header(const uint8_t *p) {
    unsigned n=il_get16(p+4);
    return !p[2] && !p[3] && n>=2U && n<=254U;
}
static inline int il_valid(const uint8_t *p, unsigned n) {
    return n>=8U && il_header(p) && il_get16(p+4)+6U==n;
}
/* Plain TCP is read-only. Every other supported request is authenticated at
 * the C3, then checked here and by the original STM32 transaction handler. */
static inline int il_read(const uint8_t *p, unsigned n) {
    return n>=8U && p[6]==1U && ((n==12U && p[7]==3U && il_get16(p+10)>0U &&
        il_get16(p+10)<=125U) || (n==9U && p[7]==0x41U && p[8]==1U));
}
static inline int il_control(const uint8_t *p, unsigned n) {
    if(n<9U || p[6]!=1U) return 0;
    if(p[7]==6U && n==12U) {
        unsigned reg=il_get16(p+8);
        return reg==5U || reg==0x284U || reg==0x285U ||
               (reg>=0x400U && reg<=0x4bfU);
    }
    if(p[7]==0x42U) return (n==9U && (p[8]==1U || p[8]==3U)) ||
                             (n==23U && p[8]==2U);
    if(p[7]==0x43U) return n==17U && p[8]==1U;
    if(p[7]!=0x41U) return 0;
    switch(p[8]) {
        case 2: return n==23U;
        case 3: return n>=17U && p[15]<=128U && n==16U+p[15];
        case 4: return n==15U;
        case 5: case 7: return n==11U;
        case 6: return n==14U && p[13]>0U && p[13]<=128U;
        case 8: case 9: case 10: return n==9U;
        default: return 0;
    }
}
static inline unsigned il_pack(uint8_t type, uint32_t seq, const uint8_t *p,
                               unsigned n, uint8_t out[IL_WIRE_MAX]) {
    uint8_t buf[IL_MAX+7U];
    unsigned i,k=0;
    if (!il_valid(p,n)) return 0;
    buf[0]=type;
    il_put16(buf+1,(uint16_t)(seq>>16)); il_put16(buf+3,(uint16_t)seq);
    memcpy(buf+5,p,n);
    il_put16(buf+5+n,il_crc(buf,5+n));
    out[k++]=0x7e;
    for(i=0;i<n+7U;i++) {
        uint8_t c=buf[i];
        if(c==0x7e || c==0x7d) { out[k++]=0x7d; c^=0x20; }
        out[k++]=c;
    }
    out[k++]=0x7e;
    return k;
}
/* A positive length is valid until the parser is fed another byte. */
static inline unsigned il_feed(IlParser *s, uint8_t ch, uint8_t type, uint32_t *seq) {
    if(ch==0x7e) {
        unsigned size=s->used;
        int complete=s->active && !s->escaped && size>=15U;
        s->used=0; s->active=1; s->escaped=0;
        if(!complete || s->buf[0]!=type || !il_valid(s->buf+5,size-7U) ||
           il_get16(s->buf+size-2U)!=il_crc(s->buf,size-2U)) return 0;
        *seq=((uint32_t)il_get16(s->buf+1)<<16)|il_get16(s->buf+3);
        return size-7U;
    }
    if(!s->active) return 0;
    if(s->used>=sizeof s->buf) {s->active=0; return 0;}
    if(s->escaped) {
        if(ch!=0x5e && ch!=0x5d) {s->active=0; return 0;}
        ch^=0x20; s->escaped=0;
    } else if(ch==0x7d) {s->escaped=1;return 0;}
    s->buf[s->used++]=ch;
    return 0;
}
#endif
