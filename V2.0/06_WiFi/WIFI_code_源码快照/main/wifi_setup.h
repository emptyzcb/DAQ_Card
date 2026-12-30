#ifndef IRONLINK_WIFI_SETUP_H
#define IRONLINK_WIFI_SETUP_H
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t ssid_len, pass_len, ssid[32], password[63];
} IlProfile;
_Static_assert(sizeof(IlProfile)==97, "profile wire size");

enum { IL_IDLE, IL_PENDING, IL_JOINING, IL_CHECKING, IL_SAVED, IL_ROLLBACK, IL_STORAGE_ERROR };
enum { IL_KEEP, IL_CONNECT_NEW, IL_RESTORE };
enum { IL_ACCEPT, IL_BAD_PROFILE, IL_BUSY, IL_WRONG_BOARD, IL_NO_STORE };
typedef struct {
    IlProfile active, pending;
    uint8_t phase;
    uint32_t token, start_epoch, stable_epoch;
    int64_t deadline, stable_since;
} IlSetup;
typedef int (*IlCommit)(const IlProfile *);

static inline int il_profile_valid(const IlProfile *p)
{
    return p->ssid_len && p->ssid_len<=sizeof p->ssid &&
        p->pass_len>=8 && p->pass_len<=sizeof p->password &&
        !memchr(p->ssid,0,p->ssid_len) && !memchr(p->password,0,p->pass_len);
}

static inline int il_trial(const IlSetup *s)
{
    return s->phase>=IL_PENDING && s->phase<=IL_CHECKING;
}

static inline int il_schedule(IlSetup *s,const IlProfile *p,uint32_t token,int64_t now)
{
    if (il_trial(s)) return IL_BUSY;
    if (!token || !il_profile_valid(p)) return IL_BAD_PROFILE;
    s->pending=*p;
    s->token=token;
    s->phase=IL_PENDING;
    /* First return the signed receipt on the current interface. */
    s->deadline=now+500;
    return IL_ACCEPT;
}

/* Called only from the gateway task. A fresh DHCP epoch and three seconds
 * of uninterrupted connectivity are required before the only NVS commit. */
static inline int il_tick(IlSetup *s,int64_t now,int ready,uint32_t epoch,IlCommit save)
{
    if (!il_trial(s)) return IL_KEEP;
    if (s->phase==IL_PENDING) {
        if (now<s->deadline) return IL_KEEP;
        s->deadline=now+30000;
        s->phase=IL_JOINING;
        s->start_epoch=epoch;
        return IL_CONNECT_NEW;
    }
    if (now>=s->deadline) {
        s->phase=IL_ROLLBACK;
    } else if (!ready || epoch==s->start_epoch) {
        s->phase=IL_JOINING;
        return IL_KEEP;
    } else if (s->phase!=IL_CHECKING || epoch!=s->stable_epoch) {
        s->stable_epoch=epoch;
        s->stable_since=now;
        s->phase=IL_CHECKING;
        return IL_KEEP;
    } else if (now-s->stable_since<3000) {
        return IL_KEEP;
    } else if (save(&s->pending)) {
        s->active=s->pending;
        s->phase=IL_SAVED;
    } else {
        s->phase=IL_STORAGE_ERROR;
    }
    memset(&s->pending,0,sizeof s->pending);
    return s->phase==IL_SAVED ? IL_KEEP : IL_RESTORE;
}

/* Addresses are in host byte order. Compare entire networks, including a
 * station with a broader prefix than the /24 used by the access point. */
static inline uint32_t il_ap_address(uint32_t ip,uint32_t mask)
{
    const uint32_t options[]={0xc0a80401u,0xc0a84d01u,0xac1e4d01u,0x0a4d4d01u};
    mask &= 0xffffff00u;
    for (unsigned i=0;i<sizeof options/sizeof options[0];++i)
        if (!ip || !mask || ((options[i]^ip)&mask)) return options[i];
    return options[0];
}
#endif
