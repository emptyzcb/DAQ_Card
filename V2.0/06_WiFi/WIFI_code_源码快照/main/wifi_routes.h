#ifndef IRONLINK_WIFI_ROUTES_H
#define IRONLINK_WIFI_ROUTES_H
#include <stdint.h>

typedef struct { uint32_t ap,sta,epoch; } IlLink;
typedef struct { uint32_t ip,epoch; } IlRoute;
static inline IlRoute il_route_open(const IlLink *l,uint32_t local_ip)
{
    if (local_ip && l->ap==local_ip) return (IlRoute){local_ip,0};
    if (local_ip && l->sta==local_ip) return (IlRoute){local_ip,l->epoch};
    return (IlRoute){0};
}
static inline int il_route_up(const IlLink *l,IlRoute route)
{
    return route.ip && (route.epoch ?
        (l->sta==route.ip && l->epoch==route.epoch) : l->ap==route.ip);
}

typedef struct { int64_t due; unsigned delay; int started; } IlRetry;
enum { IL_NOT_DUE,IL_TRY,IL_RESTART };
static inline void il_retry_reset(IlRetry *r,int64_t due)
{
    *r=(IlRetry){due,1000,0};
}
static inline void il_retry_started(IlRetry *r,int64_t now)
{
    r->started=1;
    r->due=now+15000;
}
static inline void il_retry_failed(IlRetry *r,int64_t now)
{
    r->started=0;
    r->due=now+r->delay;
    if (r->delay<16000) r->delay*=2;
}
static inline int il_retry_due(const IlRetry *r,int64_t now,int associated,int online)
{
    if (online || now<r->due) return IL_NOT_DUE;
    return (associated || r->started) ? IL_RESTART : IL_TRY;
}
#endif
