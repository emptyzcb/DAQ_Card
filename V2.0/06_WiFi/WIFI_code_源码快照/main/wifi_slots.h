#ifndef IRONLINK_WIFI_SLOTS_H
#define IRONLINK_WIFI_SLOTS_H

#include "wifi_provision.h"

/* Only the network owner accesses these slots. Never erase the fallback
 * to make room. Generation zero means that the firmware defaults are in use. */
typedef struct { unsigned current; uint32_t generation; } IlSlots;
typedef struct {
    int (*read)(unsigned,IlRecord *);
    int (*write)(unsigned,const IlRecord *);
    int (*seal)(IlRecord *,const IlProfile *);
    int (*open)(const IlRecord *,IlProfile *);
    void (*discard)(unsigned);
} IlSlotOps;

static inline int il_slots_load(IlSlots *s,const IlSlotOps *ops,const uint8_t id[3],IlProfile *p)
{
    *s=(IlSlots){0};
    for (unsigned slot=0;slot<2;++slot) {
        IlRecord r;
        if (!ops->read(slot,&r) || memcmp(r.id,id,3)) continue;
        uint32_t seq=il_u32(r.serial);
        if (!seq || (s->generation && (seq==s->generation || seq-s->generation>=0x80000000u))) continue;
        IlProfile candidate={0};
        if (ops->open(&r,&candidate) && il_profile_valid(&candidate)) {
            *p=candidate;
            *s=(IlSlots){slot,seq};
        }
        memset(&candidate,0,sizeof candidate);
    }
    return s->generation!=0;
}

static inline int il_slots_save(IlSlots *s,const IlSlotOps *ops,const uint8_t id[3],const IlProfile *p)
{
    if (!il_profile_valid(p)) return 0;
    unsigned next=s->generation ? 1-s->current : 0;
    uint32_t seq=s->generation+1;
    if (!seq) seq=1;
    IlRecord r={0},check;
    memcpy(r.id,id,3);
    il_set32(r.serial,seq);
    if (!ops->seal(&r,p) || !ops->write(next,&r)) return 0;
    IlProfile roundtrip={0};
    int ok=ops->read(next,&check) && !memcmp(&check,&r,sizeof r) &&
        ops->open(&check,&roundtrip) && !memcmp(p,&roundtrip,sizeof *p);
    memset(&roundtrip,0,sizeof roundtrip);
    if (ok) *s=(IlSlots){next,seq};
    else ops->discard(next); /* reject this candidate on the next boot as well */
    return ok;
}
#endif
