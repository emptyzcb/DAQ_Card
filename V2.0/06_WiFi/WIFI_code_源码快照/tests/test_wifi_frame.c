#include <assert.h>
#include <stdio.h>
#include "../main/wifi_frame.h"

static unsigned feed(IlParser *s,uint8_t *b,unsigned n,uint8_t type,uint32_t *seq)
{
    unsigned count=0,got=0;
    for(unsigned i=0;i<n;++i) {
        unsigned r=il_feed(s,b[i],type,seq);
        if(r) {++count; got=r;}
    }
    assert(count<=1);
    return got;
}

int main(void)
{
    IlParser s={0};
    uint32_t seq=0;
    uint8_t pkt[IL_MAX]={0x7d,0x7e,0,0,0,6,1,3,0,0,0,125},wire[IL_WIRE_MAX];
    assert(il_crc((const uint8_t*)"123456789",9)==0x4b37);
    assert(il_read(pkt,12) && !il_control(pkt,12));
    pkt[11]=126; assert(!il_read(pkt,12));
    pkt[11]=0; assert(!il_read(pkt,12));
    pkt[7]=6; pkt[9]=5; assert(il_control(pkt,12) && !il_read(pkt,12));
    pkt[9]=2; assert(!il_control(pkt,12));
    pkt[7]=0x41; pkt[8]=1; assert(il_read(pkt,9) && !il_control(pkt,9));
    pkt[8]=5; assert(!il_read(pkt,9) && !il_control(pkt,9));
    pkt[8]=9; assert(!il_read(pkt,9) && il_control(pkt,9));
    pkt[8]=10; assert(il_control(pkt,9));
    pkt[6]=0; assert(!il_control(pkt,9)); pkt[6]=1;
    pkt[7]=6; il_put16(pkt+8,0x400);
    assert(il_control(pkt,12) && !il_read(pkt,12));
    il_put16(pkt+8,0x284); assert(il_control(pkt,12));
    il_put16(pkt+8,0x285); assert(il_control(pkt,12));
    il_put16(pkt+8,0x4c0); assert(!il_control(pkt,12));
    pkt[7]=0x41; pkt[8]=2; assert(il_control(pkt,23));
    pkt[8]=3; pkt[15]=128;
    assert(il_control(pkt,144) && !il_control(pkt,143));
    pkt[8]=4; assert(il_control(pkt,15));
    pkt[8]=5; assert(il_control(pkt,11));
    pkt[8]=6; pkt[13]=128; assert(il_control(pkt,14));
    pkt[8]=7; assert(il_control(pkt,11));
    pkt[7]=0x42; pkt[8]=1; assert(il_control(pkt,9));
    pkt[8]=2; assert(il_control(pkt,23));
    pkt[7]=0x43; pkt[8]=1; assert(il_control(pkt,17));
    assert(!il_control(pkt,16));
    pkt[7]=0x44; assert(!il_control(pkt,17));
    for(unsigned n=8;n<=IL_MAX;++n) {
        il_put16(pkt+4,n-6);
        memset(pkt+7,(n&1)?0x7e:0x7d,n-7);
        for(unsigned type=IL_REQUEST;type<=IL_REPLY;++type) {
            unsigned len=il_pack(type,0x7d7e0000U+n,pkt,n,wire);
            assert(len<=sizeof wire && len>n);
            assert(feed(&s,wire,len,type^3,&seq)==0);
            wire[2]^=1; assert(feed(&s,wire,len,type,&seq)==0); wire[2]^=1;
            assert(feed(&s,wire,len,type,&seq)==n);
            assert(seq==0x7d7e0000U+n && !memcmp(s.buf+5,pkt,n));
        }
    }
    for(unsigned i=0;i<999;i++)assert(!il_feed(&s,0x55,IL_REPLY,&seq));
    unsigned len=il_pack(IL_REPLY,42,pkt,IL_MAX,wire);
    assert(feed(&s,wire,len,IL_REPLY,&seq)==IL_MAX && seq==42);
    pkt[3]=1;
    assert(!il_pack(IL_REPLY,42,pkt,IL_MAX,wire));
    puts("PASS UART fragmentation, escapes, CRC, limits, command allow-list, resync");
}
