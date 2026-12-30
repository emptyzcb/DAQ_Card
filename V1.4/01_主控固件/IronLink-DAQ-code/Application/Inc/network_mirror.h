#ifndef NETWORK_MIRROR_H
#define NETWORK_MIRROR_H
#include "network_record.h"
#include <string.h>

#define NETWORK_MIRROR_FAILED   0U
#define NETWORK_MIRROR_COMPLETE 1U
#define NETWORK_MIRROR_DEGRADED 2U
typedef int (*NetworkMirrorWrite)(unsigned slot, const NetworkRecord *record, void *context);

/* Always establish and verify the new record in the inactive sector first.
 * Only then replace the old active record. The callback must verify readback. */
static unsigned network_mirror_commit(NetworkRecord *record, const NetworkRecord *a,
                                       const NetworkRecord *b, NetworkMirrorWrite write_slot, void *context)
{
    int selected=network_record_select(a,b);
    uint32_t generation=selected==1 ? a->generation+1U : (selected==2 ? b->generation+1U : 1U);
    unsigned first=selected==1 ? 2U : 1U;
    network_record_seal(record,generation);
    if (!network_record_valid(record) || write_slot==0) return NETWORK_MIRROR_FAILED;
    if (!write_slot(first,record,context)) return NETWORK_MIRROR_FAILED;
    if (!write_slot(first==1U ? 2U : 1U,record,context)) return NETWORK_MIRROR_DEGRADED;
    return NETWORK_MIRROR_COMPLETE;
}

/* Copy the newest valid slot to the other one; never erase the selected slot. */
static unsigned network_mirror_repair(const NetworkRecord *a, const NetworkRecord *b,
                                      NetworkMirrorWrite write_slot, void *context)
{
    int selected=network_record_select(a,b); NetworkRecord record;
    if (selected==0 || write_slot==0) return NETWORK_MIRROR_FAILED;
    if (network_record_valid(a) && network_record_valid(b) && memcmp(a,b,sizeof(*a))==0)
        return NETWORK_MIRROR_COMPLETE;
    record=selected==1 ? *a : *b;
    return write_slot(selected==1 ? 2U : 1U,&record,context) ? NETWORK_MIRROR_COMPLETE : NETWORK_MIRROR_DEGRADED;
}
#endif
