/* From the project root:
 * gcc -std=c11 -Wall -Wextra -Itests/w5500 -IBSP/Inc tests/w5500/test_socket.c BSP/Src/bsp_w5500.c -o tmp/test_socket.exe
 * This fixture emulates SPI traffic at the W5500 boundary, including TCP
 * handshake pointer changes, a 2 KiB ring, and 16-bit address rollover. */
#include "main.h"
#include "bsp_w5500.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>

static uint8_t regfile[8][64], ring[8][2048], wire[2048];
static unsigned sent, wire_len, commits, failures;
static int selected, header, block, writing, next_listen;
static uint16_t address;
static uint32_t ticks;
enum fault { NONE, FAIL_PTR_READ, FAIL_TX_HEADER, FAIL_TX_DATA, DROP_PTR_WRITE,
             FAIL_COMMAND, FAIL_RX_DATA, UNSTABLE_SIZE, FAIL_PTR_VERIFY, FAIL_STATUS };
static enum fault fault;
static unsigned ptr_written, size_reads;
static int byte_frames_only, defer_rx, drop_rx, stale_tx, fail_rx_verify;
static uint8_t pending_rx[2];
static uint8_t pending_tx[8][2];
static int defer_tx, wrong_tx, no_advance;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %u: %s\n", (unsigned)__LINE__, #cond); ++failures; } } while (0)

uint32_t HAL_GetTick(void) { return ticks; }
void HAL_Delay(uint32_t ms) { ticks += ms; }
void HAL_GPIO_WritePin(int port,int pin,int high)
{
    assert(port==GPIOE && pin==GPIO_PIN_11);
    selected=!high;
    header=1;
}
static void put16(uint8_t *r,unsigned a,uint16_t v) { r[a]=v>>8; r[a+1]=(uint8_t)v; }
static uint16_t get16(uint8_t *r,unsigned a) { return (uint16_t)((r[a]<<8)|r[a+1]); }
static void command(unsigned sn,uint8_t cmd)
{
    uint8_t *r=regfile[sn];
    if(cmd==1) {
        r[3]=r[0]==1?0x13:0x22;
        put16(r,0x20,2048);
        put16(r,0x22,0); put16(r,0x24,0); put16(r,0x28,0);
    } else if(cmd==2) r[3]=(uint8_t)next_listen;
    else if(cmd==0x10) r[3]=0;
    else if(cmd==0x20) {
        if(defer_tx) memcpy(r+0x24,pending_tx[sn],2);
        uint16_t rd=get16(r,0x22), wr=get16(r,0x24);
        wire_len=(uint16_t)(wr-rd);
        for(unsigned i=0;i<wire_len && i<sizeof wire;i++) wire[i]=ring[sn][(rd+i)%2048];
        if(!no_advance) put16(r,0x22,wr);
        ++sent; r[2]|=0x10;
    } else if(cmd==0x40) {
        ++commits;
        if(defer_rx) memcpy(r+0x28,pending_rx,2);
    }
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h,uint8_t *tx,uint8_t *rx,
                                          uint16_t len,uint32_t timeout)
{
    (void)h; (void)timeout;
    assert(selected);
    unsigned i=0;
    if(header) {
        assert(len>=3);
        header=0; address=get16(tx,0); block=tx[2]>>3; writing=tx[2]&4; i=3;
        if (byte_frames_only && block%4==1 && len!=4) return HAL_ERROR;
        if ((block%4)==2 && fault==FAIL_TX_HEADER) return HAL_ERROR;
    }
    unsigned sn=block/4;
    uint8_t *r=regfile[sn];
    for(;i<len;i++,address++) {
        if(block==0) { rx[i]=address==0x39?4:0; continue; }
        if(block%4==2) {
            if(fault==FAIL_TX_DATA) return HAL_ERROR;
            ring[sn][address%2048]=tx[i]; continue;
        }
        if(block%4==3) {
            if(fault==FAIL_RX_DATA) return HAL_ERROR;
            rx[i]=ring[sn][address%2048]; continue;
        }
        assert(address<64);
        if(!writing) {
            if(address==3 && fault==FAIL_STATUS) return HAL_ERROR;
            if(address==0x24 && (fault==FAIL_PTR_READ || (fault==FAIL_PTR_VERIFY && ptr_written))) {
                rx[i]=0; return HAL_ERROR;
            }
            rx[i]=r[address];
            if(address==0x29 && fail_rx_verify && commits) return HAL_ERROR;
            if(address==0x25 && stale_tx && ptr_written) { rx[i]^=1; --stale_tx; }
            if(address==0x21 && fault==UNSTABLE_SIZE) rx[i]=(uint8_t)(size_reads++&1U);
        } else if(address==1) {
            if(fault==FAIL_COMMAND) return HAL_ERROR;
            command(sn,tx[i]);
        } else if(address==2) r[2]&=(uint8_t)~tx[i];
        else if(address==0x24 || address==0x25) {
            ptr_written=1;
            if(defer_tx) pending_tx[sn][address-0x24]=tx[i];
            else if(fault!=DROP_PTR_WRITE) r[address]=tx[i]^wrong_tx;
        } else if(address==0x28 || address==0x29) {
            if(defer_rx) pending_rx[address-0x28]=tx[i];
            else if(!drop_rx) r[address]=tx[i];
        } else r[address]=tx[i];
    }
    return HAL_OK;
}
static const uint8_t reply[]={0x4a,0x50,0,0,0,5,1,3,2,0,10};
static void start(int listener_state)
{
    fault=NONE; next_listen=listener_state; sent=wire_len=commits=ptr_written=size_reads=0;
    byte_frames_only=defer_rx=drop_rx=stale_tx=fail_rx_verify=0;
    defer_tx=wrong_tx=no_advance=0;
    memset(regfile,0,sizeof regfile); memset(ring,0xa5,sizeof ring);
    CHECK(BSP_W5500_SocketOpen(0,1,5000));
    CHECK(BSP_W5500_SocketListen(0));
}
static void connected(uint16_t base)
{
    regfile[0][3]=0x17;
    put16(regfile[0],0x22,base); put16(regfile[0],0x24,base);
}
int main(void)
{
    CHECK(BSP_W5500_Init()==4);
    uint8_t status=0xff;
    CHECK(!BSP_W5500_SocketStatusChecked(0,NULL));
    CHECK(!BSP_W5500_SocketStatusChecked(8,&status));
    CHECK(BSP_W5500_SocketStatusChecked(0,&status) && status==0);
    fault=FAIL_STATUS;
    CHECK(!BSP_W5500_SocketStatusChecked(0,&status));
    CHECK(!BSP_W5500_SocketOpen(0,BSP_W5500_SN_MR_TCP,5000));
    fault=NONE;
    start(0x16); /* SYN received before the first status poll */
    start(0x17); /* TCP established before the first status poll */
    start(0x14);
    connected(0x7dc8); /* old cached zero prepends 568 bytes in a 2 KiB ring */
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply));
    CHECK(wire_len==11 && memcmp(wire,reply,11)==0 && get16(regfile[0],0x24)==0x7dd3);
    connected(0xfffa);
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply));
    CHECK(wire_len==11 && memcmp(wire,reply,11)==0 && get16(regfile[0],0x24)==5);
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply));
    CHECK(wire_len==11 && get16(regfile[0],0x24)==16);
    for(int f=FAIL_PTR_READ;f<=FAIL_PTR_VERIFY;f++) {
        start(0x14); connected(0x3480); fault=(enum fault)f;
        if(f==FAIL_RX_DATA) {
            uint8_t buf[4];
            CHECK(BSP_W5500_SocketRecv(0,buf,4)==0 && !commits && !selected);
        } else if(f==DROP_PTR_WRITE) {
            /* An ignored write looks identical to deferred readback until SEND.
             * No bytes may leave the chip or be counted as a successful reply. */
            uint32_t tx_ok=g_w5500_diag[0].tx_completions;
            CHECK(!BSP_W5500_SocketSend(0,reply,sizeof reply) && !wire_len && !selected);
            CHECK(g_w5500_diag[0].tx_completions==tx_ok && sent<=1);
        } else {
            if(BSP_W5500_SocketSendBegin(0,reply,sizeof reply) || sent || selected) {
                printf("FAIL unsafe send with fault %d\n",f); ++failures;
            }
        }
    }
    start(0x14); connected(0x1300);
    uint8_t buf[4];
    put16(regfile[0],0x28,0xfffe);
    ring[0][2046]=1;ring[0][2047]=2;ring[0][0]=3;ring[0][1]=4;
    CHECK(BSP_W5500_SocketRecv(0,buf,4)==4 && !memcmp(buf,"\1\2\3\4",4));
    CHECK(get16(regfile[0],0x28)==2 && commits==1);
    fault=FAIL_COMMAND;
    CHECK(BSP_W5500_SocketRecv(0,buf,4)==0 && commits==1);
    fault=NONE;
    CHECK(BSP_W5500_SocketOpen(1,2,5001));
    CHECK(BSP_W5500_SocketSendBegin(1,reply,sizeof reply));
    CHECK(BSP_W5500_SocketSendPoll(1)==1 && wire_len==11 && !memcmp(wire,reply,11));
    CHECK(get16(regfile[0],0x24)==0x1300);
    /* Discovery is a separate UDP socket. Its 8-byte envelope and payload
     * may straddle a ring boundary and must be committed together. */
    const uint8_t datagram[]={192,168,1,51,0x13,0x88,0,4,'D','Q','N','C'};
    uint8_t peer[4]; uint16_t port=0;
    put16(regfile[1],0x26,12); put16(regfile[1],0x28,0xfff9);
    for(unsigned i=0;i<sizeof datagram;i++) ring[1][(2041+i)%2048]=datagram[i];
    CHECK(BSP_W5500_SocketRecvUdp(1,buf,4,peer,&port)==4 && !memcmp(buf,"DQNC",4));
    CHECK(get16(regfile[1],0x28)==5 && port==5000 && !memcmp(peer,datagram,4));
    /* First read from the field log. Emulate a delayed RX_RD readback.
     * No request may reach Modbus until RECV and pointer confirmation. */
    const uint8_t request[]={0,0xde,0,0,0,6,1,3,0,0,0,1};
    uint8_t adu[sizeof request];
    start(0x14); connected(0x1320); defer_rx=1;
    memcpy(ring[0],request,sizeof request);
    CHECK(BSP_W5500_SocketRecv(0,adu,6)==6 && commits==1);
    CHECK(BSP_W5500_SocketRecv(0,adu+6,6)==6 && commits==2);
    CHECK(get16(regfile[0],0x28)==12 && !memcmp(adu,request,sizeof request));
    start(0x14); connected(0x1320); drop_rx=1;
    const uint32_t rx_ok=g_w5500_diag[0].rx_commits;
    CHECK(BSP_W5500_SocketRecv(0,adu,12)==0 && !selected);
    CHECK(g_w5500_diag[0].last_fault==W5500_RX_MISMATCH &&
          g_w5500_diag[0].expected==12 && g_w5500_diag[0].observed==0 &&
          g_w5500_diag[0].rx_commits==rx_ok);
    start(0x14); connected(0x1320); fail_rx_verify=1;
    CHECK(g_w5500_diag[0].last_fault==W5500_RX_MISMATCH);
    CHECK(BSP_W5500_SocketRecv(0,adu,12)==0 && commits==1 && !selected);
    CHECK(g_w5500_diag[0].last_fault==W5500_RX_READBACK);
    start(0x14); connected(0x1320); stale_tx=1;
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply) && sent==1 && wire_len==11);
    start(0x14); connected(0x1320); byte_frames_only=1;
    memcpy(ring[0],request,sizeof request);
    CHECK(BSP_W5500_SocketRecv(0,adu,12)==12 && commits==1 && !memcmp(adu,request,12));
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply) && sent==1 && wire_len==11);
    CHECK(g_w5500_diag[0].rx_commits==rx_ok+1 && g_w5500_diag[0].last_fault==W5500_RX_READBACK);
    /* V2 SWD capture: before SEND, TX_WR reads 0x1437 instead of 0x1442. */
    start(0x14); connected(0x1437); defer_tx=1;
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply));
    CHECK(sent==1 && wire_len==11 && !memcmp(wire,reply,11) && get16(regfile[0],0x22)==0x1442);
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply) && sent==2 && wire_len==11);
    start(0x14); connected(0xffff); defer_tx=1;
    CHECK(BSP_W5500_SocketOpen(1,2,5001));
    CHECK(BSP_W5500_SocketSendBegin(1,reply,7));
    CHECK(BSP_W5500_SocketSend(0,reply,sizeof reply) && wire_len==11 && get16(regfile[0],0x22)==10);
    CHECK(BSP_W5500_SocketSendPoll(1)==1 && get16(regfile[1],0x22)==7);
    start(0x14); connected(0x1437); wrong_tx=1;
    CHECK(!BSP_W5500_SocketSend(0,reply,sizeof reply) && sent==0);
    start(0x14); connected(0x1437); no_advance=1;
    CHECK(!BSP_W5500_SocketSend(0,reply,sizeof reply) && sent==1);
    start(0x14); connected(0x1437); put16(regfile[0],0x22,0x1432);
    CHECK(!BSP_W5500_SocketSend(0,reply,sizeof reply) && !sent);
    /* Multi-chunk replies, nonzero TCP initial offsets, and repeated wraps. */
    uint8_t large[259];
    for(unsigned i=0;i<sizeof large;i++) large[i]=(uint8_t)i;
    for(unsigned k=0;k<32;k++) {
        start(0x14);
        connected((uint16_t)(0x7dc8+997*k));
        for(unsigned j=0;j<260;j++) {
            large[1]=(uint8_t)j;
            CHECK(BSP_W5500_SocketSend(0,large,sizeof large));
            CHECK(wire_len==259 && !memcmp(wire,large,sizeof large));
            if (failures) break;
        }
        if (failures) break;
    }
    printf("W5500 socket tests: %u failures\n",failures);
    return failures!=0;
}
