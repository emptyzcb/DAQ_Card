/* Exercise the real task one poll at a time, including the real MBAP parser.
 * The SPI driver has a separate ring/pointer-level fixture. */
#include <assert.h>
#include "../../Application/Src/Task_eth.c"
#undef printf

static uint32_t tick;
static uint8_t link, socket_state, tx_result, bad_phy, bad_status, ignore_close;
static uint8_t input[520], replies[64];
static uint16_t queued;
static unsigned closes, sent, executions, irq_reads;
uint32_t HAL_GetTick(void) { return tick; }
void vTaskDelay(uint32_t ms) { tick+=ms; }
void WifiLink_Init(void) {}
void WifiLink_Poll(void) {}
void NVIC_SystemReset(void) { assert(0); }
void LED_BLINK_SetInterval(uint32_t ms) { (void)ms; }
int BSP_CONSOLE_Write(const uint8_t *p,uint16_t n) { (void)p; return n; }
int HAL_FLASH_Unlock(void) { assert(0); return 1; }
void HAL_FLASH_Lock(void) { assert(0); }
int HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e,uint32_t *v) { (void)e;(void)v;assert(0);return 1; }
int HAL_FLASH_Program(uint32_t t,uint32_t a,uint32_t d) { (void)t;(void)a;(void)d;assert(0);return 1; }
uint8_t BSP_W5500_Init(void) { return 4; }
void BSP_W5500_SetNetInfo(const bsp_w5500_netinfo_t *info) { (void)info; }
uint8_t BSP_W5500_RegReadChecked(uint16_t reg,uint8_t *v)
{
  *v=reg==BSP_W5500_PHYCFGR ? link : 4;
  return !bad_phy;
}
uint8_t BSP_W5500_SocketStatusChecked(uint8_t sn,uint8_t *v)
{
  if (!sn && bad_status) return 0;
  *v=sn ? BSP_W5500_SOCK_UDP : socket_state;
  return 1;
}
uint8_t BSP_W5500_SocketOpen(uint8_t sn,uint8_t mode,uint16_t port)
{
  assert(!sn && mode==BSP_W5500_SN_MR_TCP && port==5000 && socket_state==0);
  socket_state=BSP_W5500_SOCK_INIT;
  return 1;
}
uint8_t BSP_W5500_SocketListen(uint8_t sn)
{
  assert(sn==0 && socket_state==BSP_W5500_SOCK_INIT);
  socket_state=BSP_W5500_SOCK_LISTEN;
  return 1;
}
uint8_t BSP_W5500_SocketIrq(uint8_t sn)
{
  assert(!sn && !g_eth_tx_pending);
  ++irq_reads;
  return 0;
}
void BSP_W5500_SocketClose(uint8_t sn)
{
  if (!sn) {
    ++closes;
    if (ignore_close) { ignore_close=0; return; }
    socket_state=BSP_W5500_SOCK_CLOSED;
    queued=0;
  }
}
uint16_t BSP_W5500_SocketRxSize(uint8_t sn) { assert(!sn); return queued; }
uint16_t BSP_W5500_SocketRecv(uint8_t sn,uint8_t *p,uint16_t n)
{
  assert(!sn && n<=queued);
  memcpy(p,input,n); queued-=n;
  memmove(input,input+n,queued);
  return n;
}
uint16_t BSP_W5500_SocketRecvUdp(uint8_t sn,uint8_t *p,uint16_t n,uint8_t ip[4],uint16_t *port)
{
  (void)p;(void)n;(void)ip;(void)port;assert(sn==1);return 0;
}
uint8_t BSP_W5500_SocketSetDestination(uint8_t sn,const uint8_t *ip,uint16_t port)
{
  (void)sn;(void)ip;(void)port;assert(0);return 0;
}
uint8_t BSP_W5500_SocketSendBegin(uint8_t sn,const uint8_t *p,uint16_t n)
{
  assert(!sn && !g_eth_tx_pending && n==12 && sent<sizeof replies);
  replies[sent++]=p[1];
  return 1;
}
uint8_t BSP_W5500_SocketSendPoll(uint8_t sn) { assert(!sn); return tx_result; }
uint16_t MODBUS_RTU_Crc16(const uint8_t *p,uint16_t n) { (void)p;(void)n;return 0; }
uint16_t MODBUS_RTU_HandleRequest(const uint8_t *p,uint16_t n,uint8_t *out,uint16_t cap)
{
  assert(n==8 && cap>=n && p[1]==6);
  ++executions;
  memcpy(out,p,n);
  return n;
}
static void feed(const uint8_t *p,uint16_t n)
{
  assert(n+queued<=sizeof input);
  memcpy(input+queued,p,n);queued+=n;
  eth_process();
}
static void connect_client(void)
{
  eth_process();
  assert(socket_state==BSP_W5500_SOCK_LISTEN);
  socket_state=BSP_W5500_SOCK_ESTABLISHED;
  eth_process();
  assert(g_eth_client_connected);
}

int main(void)
{
  uint8_t req[]={0,11,0,0,0,6,1,6,0,5,0,1, 0,12,0,0,0,6,1,6,0,5,0,2,
                 0,13,0,0,0,6,1,6,0,5,0,3};
  link=1; g_eth_initialized=1;
  connect_client();
  tick=500000;
  eth_process();
  assert(!closes);
  feed(req,4);
  bad_phy=1; eth_process(); bad_phy=0;
  bad_status=1; eth_process(); bad_status=0;
  assert(g_eth_rx_length==4 && !closes);
  tick+=1999;
  feed(req+4,24); /* finish first, second complete, partial third */
  assert(sent==1 && replies[0]==11 && executions==1);
  unsigned reads=irq_reads;
  for (int i=0;i<25;++i) { tick+=2; eth_process(); }
  assert(irq_reads==reads && sent==1 && executions==1);
  tx_result=1;
  eth_process();
  assert(sent==2 && replies[1]==12 && executions==2);
  eth_process();
  assert(g_eth_rx_length==4);
  feed(req+28,8);
  assert(sent==3 && replies[2]==13);
  eth_process();
  assert(!g_eth_rx_length);
  tick=UINT32_MAX-1000U;
  feed(req,5);
  tick+=1999U; eth_process(); assert(!closes);
  ++tick; eth_process(); assert(closes==1 && !g_eth_client_connected);
  connect_client();
  feed(req,7);
  link=0; ignore_close=1; eth_process();
  assert(!g_eth_client_connected && !g_eth_rx_length && closes==2);
  eth_process(); assert(closes==2);
  link=1; eth_process(); assert(closes==3);
  connect_client(); feed(req+12,12);
  assert(sent==4 && replies[3]==12 && executions==4);
  tx_result=0; tick+=3000U; eth_process();
  assert(closes==4 && !g_eth_tx_pending);
  connect_client();
  req[2]=1; feed(req,12); assert(closes==5 && executions==4);
  connect_client();
  req[2]=0; feed(req,24); tx_result=2; eth_process();
  assert(closes==6 && executions==5);
  connect_client();
  tx_result=1; feed(req+24,12); eth_process();
  assert(sent==6 && replies[5]==13 && executions==6);
  /* Queued partial frame: a slow ACK must not use up its RX deadline. */
  feed(req,16); tick+=2300U;
  feed(req+16,8); eth_process();
  assert(closes==6 && sent==8 && executions==8 && replies[7]==12);
  puts("PASS Ethernet task: disconnect, failed close, SPI gaps, split/combined frames, ACK, wrap");
  return 0;
}
