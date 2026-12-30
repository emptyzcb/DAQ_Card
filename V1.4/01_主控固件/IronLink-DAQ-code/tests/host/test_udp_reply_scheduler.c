#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "udp_reply_scheduler.h"

typedef struct { int begins,polls,aborts,status,fail_begin; uint16_t ports[2]; } Fake;
static int begin(const uint8_t ip[4],uint16_t port,const uint8_t *data,uint16_t len,void *p) {
    Fake *f=(Fake *)p; (void)ip; assert(len==38 && data[0]==0x44); f->ports[f->begins++]=port; return !f->fail_begin;
}
static unsigned poll(void *p) { Fake *f=(Fake *)p; ++f->polls; return (unsigned)f->status; }
static void abort_send(void *p) { ++((Fake *)p)->aborts; }
int main(void)
{
    UdpReplyScheduler s={0}; Fake f={0}; uint8_t reply[38]={0x44}, ip[4]={192,168,1,51};
    assert(udp_reply_queue(&s,reply,ip,1234,39591));
    assert(!udp_reply_queue(&s,reply,ip,1234,39591));
    udp_reply_tick(&s,10,begin,poll,abort_send,&f); assert(f.begins==1 && f.polls==0 && udp_reply_busy(&s));
    udp_reply_tick(&s,20,begin,poll,abort_send,&f); assert(f.polls==1 && f.begins==1);
    f.status=1; udp_reply_tick(&s,30,begin,poll,abort_send,&f); assert(f.begins==1 && udp_reply_busy(&s));
    udp_reply_tick(&s,40,begin,poll,abort_send,&f); assert(f.begins==2 && f.ports[0]==1234 && f.ports[1]==39591);
    udp_reply_tick(&s,50,begin,poll,abort_send,&f); assert(!udp_reply_busy(&s));
    memset(&s,0,sizeof(s)); memset(&f,0,sizeof(f));
    assert(udp_reply_queue(&s,reply,ip,1234,39591));
    udp_reply_tick(&s,0xfffffff0U,begin,poll,abort_send,&f);
    udp_reply_tick(&s,0x00000bb9U,begin,poll,abort_send,&f);
    assert(f.aborts==1 && !udp_reply_busy(&s));
    memset(&s,0,sizeof(s)); memset(&f,0,sizeof(f)); f.fail_begin=1;
    assert(udp_reply_queue(&s,reply,ip,1234,39591));
    udp_reply_tick(&s,0,begin,poll,abort_send,&f);
    assert(f.aborts==1 && !udp_reply_busy(&s));
    memset(&s,0,sizeof(s)); memset(&f,0,sizeof(f)); f.status=1;
    assert(udp_reply_queue(&s,reply,ip,39591,39591));
    udp_reply_tick(&s,0,begin,poll,abort_send,&f); udp_reply_tick(&s,1,begin,poll,abort_send,&f);
    assert(f.begins==1 && !udp_reply_busy(&s));
    return 0;
}
