#include <assert.h>
#include <string.h>
#include "network_mirror.h"

typedef struct { NetworkRecord slots[2]; int writes, fail_on; } FakeFlash;
static int write_slot(unsigned slot, const NetworkRecord *record, void *context)
{
    FakeFlash *f=(FakeFlash *)context; ++f->writes;
    memset(&f->slots[slot-1],0xff,sizeof(NetworkRecord)); /* erase target */
    if (f->writes==f->fail_on) return 0;
    f->slots[slot-1]=*record; return 1;
}
static NetworkRecord make_record(unsigned last, unsigned generation)
{
    NetworkRecord r={0}; const unsigned char ip[]={192,168,1,10}, mask[]={255,255,255,0}, gw[]={192,168,1,1};
    memcpy(r.ip,ip,4); memcpy(r.mask,mask,4); memcpy(r.gateway,gw,4);
    r.ip[3]=(unsigned char)last; r.port=5000; network_record_seal(&r,generation); return r;
}
int main(void)
{
    FakeFlash f; NetworkRecord next; int status;
    memset(&f,0xff,sizeof(f)); f.writes=0; f.fail_on=0;
    f.slots[0]=make_record(10,4); next=make_record(30,0);
    status=network_mirror_commit(&next,&f.slots[0],&f.slots[1],write_slot,&f);
    assert(status==NETWORK_MIRROR_COMPLETE && f.writes==2);
    assert(network_record_valid(&f.slots[0]) && network_record_valid(&f.slots[1]));
    assert(f.slots[0].generation==5 && memcmp(&f.slots[0],&f.slots[1],sizeof(next))==0);
    f.writes=0;
    assert(network_mirror_repair(&f.slots[0],&f.slots[1],write_slot,&f)==NETWORK_MIRROR_COMPLETE && f.writes==0);
    memset(&f,0xff,sizeof(f)); f.writes=0; f.fail_on=1; f.slots[0]=make_record(10,4); next=make_record(30,0);
    assert(network_mirror_commit(&next,&f.slots[0],&f.slots[1],write_slot,&f)==NETWORK_MIRROR_FAILED);
    assert(network_record_select(&f.slots[0],&f.slots[1])==1 && f.slots[0].ip[3]==10);
    memset(&f,0xff,sizeof(f)); f.writes=0; f.fail_on=2; f.slots[0]=make_record(10,4); next=make_record(30,0);
    assert(network_mirror_commit(&next,&f.slots[0],&f.slots[1],write_slot,&f)==NETWORK_MIRROR_DEGRADED);
    assert(network_record_select(&f.slots[0],&f.slots[1])==2 && f.slots[1].ip[3]==30);
    f.writes=0; f.fail_on=0;
    assert(network_mirror_repair(&f.slots[0],&f.slots[1],write_slot,&f)==NETWORK_MIRROR_COMPLETE && f.writes==1);
    assert(memcmp(&f.slots[0],&f.slots[1],sizeof(next))==0);
    f.slots[0]=make_record(10,4); f.slots[1]=make_record(30,5); f.writes=0; f.fail_on=0;
    assert(network_mirror_repair(&f.slots[0],&f.slots[1],write_slot,&f)==NETWORK_MIRROR_COMPLETE);
    assert(f.slots[0].ip[3]==30 && f.slots[1].ip[3]==30);
    f.slots[0]=make_record(10,4); f.slots[1]=make_record(30,5); f.writes=0; f.fail_on=1;
    assert(network_mirror_repair(&f.slots[0],&f.slots[1],write_slot,&f)==NETWORK_MIRROR_DEGRADED);
    assert(network_record_valid(&f.slots[1]) && f.slots[1].ip[3]==30);
    next=make_record(255,0); f.writes=0;
    assert(network_mirror_commit(&next,&f.slots[0],&f.slots[1],write_slot,&f)==NETWORK_MIRROR_FAILED && f.writes==0);
    return 0;
}
