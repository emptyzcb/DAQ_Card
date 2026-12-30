/* End-to-end virtual modem, deterministic ticks, fake flash, no real endpoints. */
#include "cell_store.h"
#include "cell_wire.h"
#include "datahub.h"
#include "bsp_current_input.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static uint32_t now, pressed;
static int power, keys, no_sim, denied, pdp, opens, sends, write_count, corrupt, sensors;
static int need, errors, drop, use_generic, timeout;
static uint8_t rx[4096], peer[512];
static unsigned used, offset, waiting;
static CellRecord flash[2];
uint32_t Cell_Now(void) { return now; }
void Cell_Wait(uint32_t ms) { now += ms; }
void Cell_PowerKey(int p)
{
  if (p) pressed=now;
  else { assert(now-pressed==700 && !power); power=1; ++keys; }
}
void Cell_Lock(void) {}
void Cell_Unlock(void) {}
void Cell_LoadSlot(unsigned index, CellRecord *r) { assert(index<2); *r=flash[index]; }
int Cell_ProgramSlot(unsigned index,const CellRecord *r)
{
  assert(index<2);
  flash[index]=*r;
  ++write_count;
  if (corrupt) flash[index].crc ^= 0x10;
  return 1;
}
void DataHub_GetDigitalIo(DataHubDigitalIoData *s) { memset(s,0,sizeof(*s)); s->input_mask=5; }
void DataHub_GetAd7606(DataHubAd7606Data *s) { memset(s,0,sizeof(*s)); }
int BSP_CURRENT_INPUT_Get(uint8_t index,BSP_CurrentReading *s) { s->ua=12345; return !index; }
void DataHub_GetRs485Sensor(uint8_t i,DataHubRs485SensorData *s)
{
  memset(s,0,sizeof(*s)); assert(i<32);
  if (i<sensors) {
    s->configured=s->enabled=s->last_ok=1;
    s->slave_addr=247; s->quantity=16; s->function=4; s->reg_start=65500;
    s->timestamp_ms=0xFFFFFFFFU; memset(s->values,0xFF,sizeof(s->values));
  }
}
static void add(const void *s,size_t n)
{
  if (used==offset) used=offset=0;
  assert(used+n<=sizeof(rx));
  memcpy(rx+used,s,n); used+=(unsigned)n;
}
static void text(const char *s) { add(s,strlen(s)); }
int Cell_Receive(void)
{
  if (errors) { --errors; return -2; }
  return offset<used ? rx[offset++] : -1;
}
static void receive(const void *p,unsigned len)
{
  assert(len<=sizeof(peer) && !waiting);
  memcpy(peer,p,len); waiting=len;
  text("\r\n+QIURC: \"recv\",0\r\n");
}
int Cell_Transmit(const uint8_t *p,uint16_t len)
{
  char header[50];
  if (need) {
    assert(need==len);
    need=0;
    if (drop) { text("SEND FAIL\r\n"); return 1; }
    text("\r\nSEND OK\r\n");
    if (p[0]==0x10) receive("\x20\x02\x00\x00",4);
    else if (p[0]==0x82) receive("\x90\x03\x00\x01\x00",5);
    else if (p[0]==0xC0) receive("\xD0\x00",2);
    else { assert(p[0]=='{' || p[0]==0x30); ++sends; }
    return 1;
  }
  assert(len && p[len-1]=='\r');
  if (!power) return 1;
  const char *cmd=(const char *)p;
  if (!strcmp(cmd,"AT+CPIN?\r")) {
    if (no_sim==1) { text("+CME ERROR: 10\r\n"); return 1; }
    if (no_sim==3) { text("+CME ERROR: SIM PUK required\r\n"); return 1; }
    text(no_sim==2 ? "+CPIN: SIM PIN\r\n" : "+CPIN: READY\r\n");
  } else if (!strcmp(cmd,"AT+CSQ\r")) text("+CSQ: 23,99\r\n");
  else if (!strcmp(cmd,"AT+CEREG?\r")) text(denied ? "+CEREG: 0,3\r\n" : "+CEREG: 0,5\r\n");
  else if (!strcmp(cmd,"AT+CGATT?\r")) text("+CGATT: 1\r\n");
  else if (!strncmp(cmd,"AT+QIACT",8) && use_generic) { text("ERROR\r\n"); return 1; }
  else if (!strcmp(cmd,"AT+QIACT?\r")) { if (pdp) text("+QIACT: 1,1,1\r\n"); }
  else if (!strcmp(cmd,"AT+CGACT?\r")) { if (pdp) text("+CGACT: 1,1\r\n"); }
  else if (!strcmp(cmd,"AT+QIACT=1\r") || !strcmp(cmd,"AT+CGACT=1,1\r")) pdp=1;
  else if (!strncmp(cmd,"AT+QIOPEN=",10)) {
    ++opens; text("OK\r\n"); if (!timeout) text("+QIOPEN: 0,0\r\n"); return 1;
  } else if (!strncmp(cmd,"AT+QISEND=",10)) {
    need=atoi(cmd+12); assert(need>0); text("\r\n> "); return 1;
  } else if (!strncmp(cmd,"AT+QIRD=",8)) {
    snprintf(header,sizeof(header),"+QIRD: %u\r\n",waiting); text(header);
    add(peer,waiting); waiting=0; text("\r\n");
  } else if (strcmp(cmd,"AT\r") && strcmp(cmd,"ATE0\r") && strcmp(cmd,"AT+CMEE=1\r")
             && strcmp(cmd,"AT+QICLOSE=0,2\r")) assert(!"Unexpected AT command");
  text("OK\r\n");
  return 1;
}
static uint16_t reg(unsigned i) { uint16_t r; assert(Cell_Read(0x290+i,&r)); return r; }
static int save(unsigned mode, unsigned interval)
{
  uint8_t req[17]={0,1,0,0,0,11,1,0x43,1,0x4c,1,0,(uint8_t)mode,7,91,0,(uint8_t)interval};
  uint8_t out[10];
  assert(Cell_HandleSettings(req,sizeof(req),out)==10);
  assert(out[1]==1 && out[5]==4 && out[7]==0x43 && out[8]==1);
  return out[9];
}
static void step(uint32_t ms) { now+=ms; Cell_Step(); }
static void check_wire(void)
{
  CellWire w;
  uint8_t packet[500]; size_t n,i;
  Wire_Init(&w,"IL123",1);
  assert(Wire_Frame(&w,WIRE_CONNECT,packet,sizeof(packet),NULL,0)==19);
  assert(!memcmp(packet,"\x10\x11\x00\x04MQTT\x04\x02\x00\x3c\x00\x05IL123",19));
  assert(Wire_Input(&w,0x20) && Wire_Input(&w,2) && Wire_Input(&w,0));
  assert(!Wire_Input(&w,5)); /* Broker rejected connection. */
  Wire_Init(&w,"IL123",1); w.connack=w.suback=1;
  strcpy(w.report,w.get);
  n=Wire_Frame(&w,WIRE_DATA,packet,sizeof(packet),"STATUS",6);
  for(i=0;i<n;i++) assert(Wire_Input(&w,packet[i]));
  assert(w.request); w.request=0;
  packet[0]=0x31;
  for(i=0;i<n;i++) assert(Wire_Input(&w,packet[i]));
  assert(!w.request);
  assert(Wire_Input(&w,0x30) && Wire_Input(&w,0xff) && !Wire_Input(&w,0xff));
}
int main(void)
{
  Cell_Init(); check_wire();
  assert(reg(0)==0x4C01 && reg(13)==0 && reg(15)==30);
  assert(save(3,20)==2 && save(0,0)==2 && write_count==0);
  assert(save(1,30)==0 && save(1,30)==0 && write_count==1);
  corrupt=1;
  assert(save(2,5)==1);
  Cell_Init(); assert(reg(13)==1 && reg(15)==30);
  corrupt=0;
  now=0xffffe000UL;
  Cell_RunInit("","ILT");
  for (int i=0;i<25 && reg(1)!=CELL_READY;i++) step(1500);
  assert(keys==1 && !opens && !sends && pdp && reg(1)==CELL_READY);
  assert(reg(3)==1 && reg(4)==5 && reg(5)==23 && reg(6)==CELL_NO_HOST);
  no_sim=1; step(16000); assert(reg(6)==CELL_NO_SIM && reg(3)==2 && !(reg(2)&CELL_PDP_OK));
  no_sim=2; step(6000); assert(reg(6)==CELL_PIN);
  no_sim=3; step(6000); assert(reg(6)==CELL_PIN && reg(3)==4);
  no_sim=0; denied=1; step(6000); assert(reg(6)==CELL_REG_DENIED);
  denied=0; use_generic=1; pdp=0; step(8000); assert(pdp && reg(1)==CELL_READY && !opens);
  use_generic=0; Cell_RunInit("test.invalid","ILT");
  step(500); assert(keys==1 && opens==1 && sends==1 && reg(1)==CELL_ONLINE);
  receive("STATUS\n",7); step(3000); assert(reg(11)==1 && sends==2);
  receive("WRITE 1\n",8); step(3000); assert(reg(11)==1 && sends==2);
  text("+QIURC: \"closed\",0\r\n"); step(20); assert(reg(1)==CELL_RETRY && !(reg(2)&CELL_CONNECTED));
  step(3000); assert(opens==2 && reg(1)==CELL_ONLINE);
  drop=1; step(31000); assert(reg(6)==CELL_SEND);
  drop=0; timeout=1; step(3000); assert(reg(6)==CELL_SOCKET);
  timeout=0; assert(save(2,10)==0); Cell_Init(); assert(reg(13)==2 && reg(15)==10);
  Cell_RunInit("test.invalid","ILT");
  step(500); assert(reg(1)==CELL_ONLINE && reg(10)==1);
  step(31000); assert(reg(1)==CELL_ONLINE && reg(10)==2);
  {
    uint8_t packet[96];
    CellWire w;
    Wire_Init(&w,"ILT",1); strcpy(w.report,w.get);
    size_t len=Wire_Frame(&w,WIRE_DATA,packet,sizeof(packet),"STATUS",6);
    receive(packet,(unsigned)len);
    step(2500);
    assert(reg(11)==1 && reg(10)==3);
  }
  sensors=32; step(11000);
  for(int i=0;i<7;i++) step(25);
  assert(reg(10)==4);
  errors=1; step(1); assert(reg(12)==1 && reg(6)==CELL_UART);
  step(3000); assert(reg(1)==CELL_ONLINE);
  assert(save(0,30)==0); step(100);
  assert(!(reg(2)&CELL_CONNECTED) && reg(1)==CELL_READY);
  puts("PASS: modem power, SIM, registration, PDP, missing host, TCP, MQTT, STATUS, retry, flash, 32 sensors");
  return 0;
}
