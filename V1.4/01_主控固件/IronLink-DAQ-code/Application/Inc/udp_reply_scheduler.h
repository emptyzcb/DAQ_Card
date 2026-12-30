#ifndef UDP_REPLY_SCHEDULER_H
#define UDP_REPLY_SCHEDULER_H
#include <stdint.h>
#include <string.h>

/* UDP replies are issued across task iterations so socket 1 never waits for SEND_OK
 * while socket 0 has TCP work. poll returns 0=pending, 1=sent, 2=failed. */
typedef struct {
    uint8_t payload[38], target[4], phase, active;
    uint16_t target_port, legacy_port;
    uint32_t started;
} UdpReplyScheduler;
typedef int (*UdpReplyBegin)(const uint8_t *,uint16_t,const uint8_t *,uint16_t,void *);
typedef unsigned (*UdpReplyPoll)(void *);
typedef void (*UdpReplyAbort)(void *);

static int udp_reply_busy(const UdpReplyScheduler *s) { return s->phase!=0U; }
static int udp_reply_queue(UdpReplyScheduler *s,const uint8_t payload[38],const uint8_t target[4],uint16_t port,uint16_t legacy)
{
    if (udp_reply_busy(s) || port==0U) return 0;
    memcpy(s->payload,payload,38); memcpy(s->target,target,4); s->target_port=port;
    s->legacy_port=legacy; s->phase=1U; s->active=0U; return 1;
}
static void udp_reply_tick(UdpReplyScheduler *s,uint32_t now,UdpReplyBegin begin,UdpReplyPoll poll,UdpReplyAbort abort_send,void *context)
{
    static const uint8_t broadcast[4]={255,255,255,255}; unsigned result;
    if (!udp_reply_busy(s)) return;
    if (s->active) {
        result=poll(context);
        if (result==0U && (uint32_t)(now-s->started)<3000U) return;
        if (result!=1U) { abort_send(context); s->active=0U; s->phase=0U; return; }
        s->active=0U;
        s->phase=(s->phase==1U && s->legacy_port!=0U && s->legacy_port!=s->target_port) ? 2U : 0U;
        return;
    }
    if (!begin(s->phase==1U ? s->target : broadcast,
               s->phase==1U ? s->target_port : s->legacy_port,s->payload,38U,context)) {
        abort_send(context); s->phase=0U; return;
    }
    s->started=now; s->active=1U;
}
#endif
