#include <assert.h>
#include <stdio.h>
#include "../main/wifi_routes.h"

int main(void)
{
    IlLink l={.ap=0xc0a80401,.sta=0,.epoch=1};
    IlRoute local=il_route_open(&l,l.ap);
    assert(il_route_up(&l,local));
    assert(!il_route_up(&l,il_route_open(&l,0)));
    l.sta=0xc0a80113; ++l.epoch;
    IlRoute lan=il_route_open(&l,l.sta);
    assert(il_route_up(&l,lan));
    assert(il_route_up(&l,local));
    ++l.epoch;
    assert(!il_route_up(&l,lan) && il_route_up(&l,local));
    l.sta=0;
    assert(!il_route_up(&l,lan) && il_route_up(&l,local));
    l.ap=0xc0a84d01;
    assert(!il_route_up(&l,local));
    IlRetry r={0};
    il_retry_reset(&r,1000);
    assert(!il_retry_due(&r,999,0,0));
    assert(il_retry_due(&r,1000,0,0));
    il_retry_started(&r,1000);
    assert(!il_retry_due(&r,1200,0,0));
    il_retry_failed(&r,1300);
    assert(!il_retry_due(&r,2299,0,0));
    assert(il_retry_due(&r,2300,0,0));
    for (int i=0;i<20;i++) {
        il_retry_started(&r,3000);
        il_retry_failed(&r,3100);
    }
    assert(!il_retry_due(&r,18000,0,0));
    assert(il_retry_due(&r,19100,0,0));
    il_retry_started(&r,20000);
    assert(!il_retry_due(&r,35000,1,1));
    assert(!il_retry_due(&r,21000,1,0));
    assert(il_retry_due(&r,35000,1,0)==IL_RESTART);
    puts("PASS independent AP and router sessions, stale leases, reconnect bounds, DHCP recovery");
}
