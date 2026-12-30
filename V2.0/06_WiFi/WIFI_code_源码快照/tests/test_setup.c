/* Host-only checks. Use the firmware's clock and persistence boundary. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../main/wifi_setup.h"

static int saved;
static IlProfile stored;
static int commit(const IlProfile *p) { stored=*p; ++saved; return 1; }
static int fail(const IlProfile *p) { (void)p; return 0; }
static const IlProfile old={3,8,"old","password"};
static const IlProfile next={3,10,"new","0123456789"};

int main(void)
{
    IlSetup s={.active=old};
    IlProfile invalid=next;
    invalid.pass_len=7;
    assert(il_schedule(&s,&invalid,8,0)==IL_BAD_PROFILE);
    invalid=next; invalid.ssid[1]=0;
    assert(il_schedule(&s,&invalid,8,0)==IL_BAD_PROFILE);
    invalid=next; invalid.ssid_len=33;
    assert(il_schedule(&s,&invalid,8,0)==IL_BAD_PROFILE);
    assert(!il_schedule(&s,&next,8,1000));
    assert(il_schedule(&s,&old,9,1000)==IL_BUSY && s.token==8);
    assert(il_tick(&s,1001,1,1,commit)==IL_KEEP);
    assert(il_tick(&s,1600,1,1,commit)==IL_CONNECT_NEW);
    /* Old DHCP events before a fresh connection cannot commit a trial. */
    assert(il_tick(&s,5001,1,1,commit)==IL_KEEP && !saved);
    assert(il_tick(&s,5100,1,2,commit)==IL_KEEP);
    assert(il_tick(&s,6500,0,3,commit)==IL_KEEP);
    assert(il_tick(&s,6600,1,4,commit)==IL_KEEP);
    assert(il_tick(&s,9400,1,4,commit)==IL_KEEP && !saved);
    assert(il_tick(&s,9700,1,4,commit)==IL_KEEP && saved==1);
    assert(!memcmp(&stored,&next,sizeof next) && !memcmp(&s.active,&next,sizeof next));
    assert(s.phase==IL_SAVED && s.token==8);
    assert(il_tick(&s,50000,1,4,commit)==IL_KEEP && saved==1);

    assert(!il_schedule(&s,&old,9,51000));
    assert(il_tick(&s,52000,1,4,commit)==IL_CONNECT_NEW);
    assert(il_tick(&s,83000,0,5,commit)==IL_RESTORE);
    assert(s.phase==IL_ROLLBACK && saved==1 && !memcmp(&s.active,&next,sizeof next));
    assert(!il_schedule(&s,&old,10,85000));
    assert(il_tick(&s,86000,0,5,fail)==IL_CONNECT_NEW);
    assert(il_tick(&s,87000,1,6,fail)==IL_KEEP);
    assert(il_tick(&s,90500,1,6,fail)==IL_RESTORE);
    assert(s.phase==IL_STORAGE_ERROR && !memcmp(&s.active,&next,sizeof next));
    IlProfile zero={0};
    assert(!memcmp(&s.pending,&zero,sizeof zero));
    /* Power lost during trial: only the previously stored profile is restored. */
    assert(!il_schedule(&s,&old,11,91000));
    assert(il_tick(&s,92000,0,7,commit)==IL_CONNECT_NEW);
    IlSetup restart={.active=stored};
    assert(!memcmp(&restart.active,&next,sizeof next));
    assert(il_ap_address(0xc0a80400u,0xffffff00u)!=0xc0a80401u);
    assert(il_ap_address(0xc0a80132u,0xffffff00u)==0xc0a80401u);
    assert((il_ap_address(0xc0a80132u,0xffff0000u)>>16)!=0xc0a8u);
    puts("PASS validation, busy, independent DHCP epoch, stability, save once, rollback, recovery, other subnet");
    return 0;
}
