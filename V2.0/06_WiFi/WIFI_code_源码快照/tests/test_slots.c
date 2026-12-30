/* Torn writes, unreadable slots and generation wrap. No device or network. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/wifi_slots.h"

static IlRecord slots[2];
static int torn, disagree, fail_write, nwrite;
/* A deterministic stand-in, never compiled into the device. AES is tested separately. */
static int encode(IlRecord *r,const IlProfile *p) {
    memcpy(r->body,p,sizeof *p);
    r->tag[0]=42;
    return 1;
}
static int decode(const IlRecord *r,IlProfile *p) {
    memcpy(p,r->body,sizeof *p);
    return r->tag[0]==42;
}
static int read_record(unsigned slot,IlRecord *r) {
    *r=slots[slot];
    if (disagree) r->serial[3]^=3;
    return 1;
}
static int write_record(unsigned slot,const IlRecord *r) {
    nwrite++;
    if (fail_write) return 0;
    slots[slot]=*r;
    if (torn) slots[slot].tag[0]=0;
    return 1;
}
static void discard(unsigned slot){memset(&slots[slot],0,sizeof slots[slot]);}
static const IlSlotOps ops={read_record,write_record,encode,decode,discard};
static const uint8_t id[3]={1,2,3};
static const IlProfile a={3,8,"old","password"},b={3,10,"new","0123456789"};
int main(void)
{
    IlSlots s={0};
    IlProfile p={0};
    assert(!il_slots_load(&s,&ops,id,&p));
    assert(il_slots_save(&s,&ops,id,&a));
    assert(s.current==0 && s.generation==1 && nwrite==1);
    assert(il_slots_load(&s,&ops,id,&p) && !memcmp(&p,&a,sizeof p));
    torn=1;
    assert(!il_slots_save(&s,&ops,id,&b));
    assert(s.current==0 && s.generation==1);
    torn=0;
    assert(il_slots_load(&s,&ops,id,&p) && !memcmp(&p,&a,sizeof p));
    fail_write=1;
    assert(!il_slots_save(&s,&ops,id,&b) && s.current==0);
    fail_write=0;
    disagree=1;
    assert(!il_slots_save(&s,&ops,id,&b) && s.current==0);
    disagree=0;
    /* An apparently successful write with failed readback must not win at reboot. */
    assert(il_slots_load(&s,&ops,id,&p) && !memcmp(&p,&a,sizeof p));
    assert(il_slots_save(&s,&ops,id,&b));
    assert(s.current==1 && s.generation==2);
    assert(il_slots_load(&s,&ops,id,&p) && !memcmp(&p,&b,sizeof p));
    slots[1].id[0]=9;
    assert(il_slots_load(&s,&ops,id,&p) && !memcmp(&p,&a,sizeof p));
    slots[1].id[0]=1;
    slots[1].body[0]=55;
    assert(il_slots_load(&s,&ops,id,&p) && !memcmp(&p,&a,sizeof p));
    il_set32(slots[0].serial,UINT32_MAX);
    assert(il_slots_load(&s,&ops,id,&p));
    assert(il_slots_save(&s,&ops,id,&b) && s.generation==1);
    assert(il_slots_load(&s,&ops,id,&p) && !memcmp(&p,&b,sizeof p));
    puts("PASS dual slots, generation wrap, board identity, torn writes, readback, invalid profiles");
}
