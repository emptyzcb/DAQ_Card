/* Windows-only test harness. Exercise the production session parser with
 * Windows CNG instead of mbedTLS, using the real mini program request bytes. */
#include <assert.h>
#include <stdio.h>
#include <windows.h>
#include <bcrypt.h>
#include "../main/wifi_session.h"
#include "../main/wifi_provision.h"
static unsigned calls;
static unsigned setup_calls;
static unsigned local(const uint8_t *req,unsigned n,uint8_t *out)
{
    assert(n==9 && req[7]==0x45 && req[8]==1);
    ++setup_calls; memcpy(out,req,9); out[9]=0;
    il_put16(out+4,4); return 10;
}
static int64_t tick=1;
static int64_t mock_time(void) { return tick; }
static void deterministic_nonce(void *p,size_t n) {
    for(unsigned i=0;i<n;i++) ((uint8_t*)p)[i]=(uint8_t)i;
}
static int win_hmac(const uint8_t *p, unsigned n, uint8_t *tag) {
    unsigned char key[]="0123456789abcdef0123456789abcdef";
    BCRYPT_ALG_HANDLE alg;
    BCRYPT_HASH_HANDLE hash;
    assert(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,BCRYPT_ALG_HANDLE_HMAC_FLAG)==0);
    assert(BCryptCreateHash(alg,&hash,NULL,0,key,32,0)==0);
    assert(BCryptHashData(hash,(PUCHAR)p,n,0)==0);
    assert(BCryptFinishHash(hash,tag,32,0)==0);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg,0);
    return 1;
}
static unsigned exchange(const uint8_t *p,unsigned n,uint8_t *out,uint32_t gen) {
    assert(gen==1 && il_valid(p,n) && il_control(p,n));
    ++calls;
    memcpy(out,p,n);
    if(p[7]==65) {out[n++]=0; il_put16(out+4,n-6);}
    return n;
}
static const SessionOps ops={mock_time,deterministic_nonce,win_hmac,exchange,local};
static unsigned parse(const char *s,uint8_t *p){
    unsigned n=0;
    assert(strlen(s)%2==0 && strlen(s)<=IL_MAX*2);
    while(*s) {
        unsigned value;
        assert(sscanf(s,"%02x",&value)==1);
        p[n++]=(uint8_t)value;
        s+=2;
    }
    return n;
}
static void challenge(Peer *p) {
    uint8_t q[]={0,1,0,0,0,3,1,68,0},out[IL_MAX];
    p->used=sizeof q; memcpy(p->rx,q,sizeof q);
    assert(il_request(&ops,p,out,1)==25 && out[8]==0);
}
/* Optional stdin/stdout bridge for the desktop client's loopback test.
 * Real challenge, HMAC, allowlist, UART framing and response signing. */
static void roundtrip(uint8_t kind,const uint8_t *adu,unsigned n) {
    uint8_t wire[IL_WIRE_MAX]; IlParser s={0};
    uint32_t seq=0; unsigned got=0;
    unsigned count=il_pack(kind,0x7e7dU,adu,n,wire);
    for(unsigned i=0;i<count;i++) got=il_feed(&s,wire[i],kind,&seq);
    assert(got==n && seq==0x7e7dU && memcmp(adu,s.buf+5,n)==0);
}
static unsigned board_reply(const uint8_t *q,unsigned n,uint8_t *out,uint32_t gen) {
    assert(gen==1 && (il_read(q,n)||il_control(q,n)));
    roundtrip(IL_REQUEST,q,n);
    memset(out,0,IL_MAX);
    memcpy(out,q,9);
    unsigned size=10;
    if(q[7]==3) {
        assert(n==12 && il_get16(q+8)==7 && il_get16(q+10)==1);
        out[8]=2; il_put16(out+9,0x0200); size=11;
    } else if(q[7]==6) {
        memcpy(out,q,n); size=n;
    } else if(q[7]==0x41) {
        switch(q[8]) {
        case 2: size=14; break;
        case 3: case 4: size=18; break;
        case 5: size=15; break;
        case 6: size=15U+q[13]; out[14]=q[13]; break;
        default: assert(0);
        }
    } else if(q[7]==0x42 && q[8]==1) size=36;
    il_put16(out+4,size-6);
    roundtrip(IL_REPLY,out,size);
    return size;
}
/* CNG replaces only the embedded AES-GCM library in this Windows fixture. */
static int open_test(const IlRecord *r, IlProfile *profile)
{
    const uint8_t purpose[]=IL_CONFIG_KEY_LABEL;
    uint8_t derived[32];
    assert(win_hmac(purpose,sizeof purpose-1,derived));
    BCRYPT_ALG_HANDLE alg;
    BCRYPT_KEY_HANDLE key;
    assert(BCryptOpenAlgorithmProvider(&alg,BCRYPT_AES_ALGORITHM,NULL,0)==0);
    assert(BCryptSetProperty(alg,BCRYPT_CHAINING_MODE,(PUCHAR)BCRYPT_CHAIN_MODE_GCM,
                             sizeof(BCRYPT_CHAIN_MODE_GCM),0)==0);
    assert(BCryptGenerateSymmetricKey(alg,&key,NULL,0,derived,sizeof derived,0)==0);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce=(PUCHAR)r->iv; info.cbNonce=12;
    info.pbAuthData=(PUCHAR)r; info.cbAuthData=7;
    info.pbTag=(PUCHAR)r->tag; info.cbTag=16;
    ULONG bytes=0;
    NTSTATUS rc=BCryptDecrypt(key,(PUCHAR)r->body,sizeof r->body,&info,NULL,0,
                              (PUCHAR)profile,sizeof *profile,&bytes,0);
    BCryptDestroyKey(key);
    BCryptCloseAlgorithmProvider(alg,0);
    return rc==0 && bytes==sizeof *profile;
}
static int persist_test(const IlProfile *p)
{
    return p->pass_len==16 && !memcmp(p->password,"caseSensitive123",16);
}
static unsigned provision(const uint8_t *p,unsigned n,uint8_t *out)
{
    static IlGateway gw={.id={0xa0,0xb2,0xc3},.ap_ip=0xc0a80401u,.can_store=1,
                         .setup={.active={3,8,"old","password"}}};
    if (p[8]==1 && gw.setup.phase==IL_PENDING) {
        assert(il_tick(&gw.setup,1000,0,1,persist_test)==IL_CONNECT_NEW);
        gw.router_ip=0xc0a8013f;
        il_tick(&gw.setup,2100,1,2,persist_test);
        il_tick(&gw.setup,5500,1,2,persist_test);
    }
    return il_gateway_request(&gw,p,n,out,10,open_test);
}
static int serve(void) {
    Peer peer={0};
    SessionOps parser=ops;
    parser.exchange=board_reply;
    parser.gateway=provision;
    char line[IL_MAX*2+4]; uint8_t out[IL_MAX];
    while(fgets(line,sizeof line,stdin)) {
        line[strcspn(line,"\r\n")]=0;
        peer.used=parse(line,peer.rx);
        unsigned n=il_request(&parser,&peer,out,1);
        for(unsigned i=0;i<n;i++) printf("%02x",out[i]);
        putchar('\n'); fflush(stdout);
    }
    return 0;
}
int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"--stdio")) return serve();
    assert(argc==3);
    IlGateway gw={.id={0xa0,0xb2,0xc3}};
    char password[21];
    assert(il_ap_password(gw.id,win_hmac,password) && !strcmp(password,"68c0894f0ed452c59081"));
    uint8_t probe[12]="ILW2", ans[16];
    assert(!il_discover(&gw,probe,11,ans));
    assert(il_discover(&gw,probe,12,ans)==16 && !memcmp(ans,probe,12) && ans[12]==0xa0);
    probe[0]=0; assert(!il_discover(&gw,probe,12,ans));
    Peer p={0};
    uint8_t out[IL_MAX],expected[IL_MAX];
    unsigned size=parse(argv[2],expected);
    uint8_t plain[]={0,1,0,0,0,3,1,65,9};
    p.used=sizeof plain;memcpy(p.rx,plain,p.used);
    assert(il_request(&ops,&p,out,1)==9 && out[8]==1 && !calls);
    challenge(&p);
    p.used=parse(argv[1],p.rx);
    tick+=5000;
    assert(il_request(&ops,&p,out,1)==9 && out[8]==3 && !calls);
    challenge(&p);
    p.used=parse(argv[1],p.rx);
    p.rx[p.used-1]^=1;
    assert(il_request(&ops,&p,out,1)==9 && out[8]==3 && !calls);
    p.rx[p.used-1]^=1;
    assert(il_request(&ops,&p,out,1)==9 && out[8]==3 && !calls);
    challenge(&p);
    p.used=parse(argv[1],p.rx);
    assert(il_request(&ops,&p,out,1)==size && !memcmp(out,expected,size) && calls==1);
    assert(il_request(&ops,&p,out,1)==9 && out[8]==3 && calls==1);
    uint8_t status[]={0,1,0,0,0,3,1,0x45,1};
    memcpy(p.rx,status,9); p.used=9;
    assert(il_request(&ops,&p,out,1)==9 && out[8]==1 && !setup_calls);
    challenge(&p);
    const uint8_t auth[]={0,2,0,0,0,37,1,0x44,1,0x45,1};
    p.used=43; memcpy(p.rx,auth,11);
    assert(sign_frame(&ops,0,&p,p.rx,11,p.rx+11));
    assert(il_request(&ops,&p,out,1)==44 && out[9]==0x45 && out[11]==0);
    assert(setup_calls==1 && calls==1);
    assert(il_request(&ops,&p,out,1)==9 && out[8]==3 && setup_calls==1);
    return 0;
}
