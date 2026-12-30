/* Exercise the production ISR, request filter, Modbus TCP and timeouts. */
#include <assert.h>
#include <stdio.h>
#include "stm32h7xx_hal.h"
#include "wifi_link.h"
#include "wifi_frame.h"
#include "Task_eth.h"
#include "io_config_storage.h"

FakeUsart usart;
static uint32_t now;
static unsigned calls;
static IO_CONFIG_Info image;
uint32_t HAL_GetTick(void) {return now;}
uint8_t IO_CONFIG_GetInfo(IO_CONFIG_Info *info) {*info=image;return 1;}
uint16_t AppTask_HandleTcpAdu(const uint8_t *p,uint16_t n,uint8_t *resp,uint16_t cap)
{
    assert(n<=cap && il_valid(p,n));
    ++calls;
    memcpy(resp,p,n);
    return n;
}
static uint8_t tx[IL_WIRE_MAX];
static unsigned send_request(const uint8_t *p,unsigned n)
{
    unsigned size=il_pack(IL_REQUEST,0x12347e7dU,p,n,tx);
    assert(size);
    usart.ISR=USART_ISR_RXNE_RXFNE;
    for(unsigned i=0;i<size;++i) {
        usart.RDR=tx[i];
        USART3_IRQHandler();
    }
    return size;
}
static void receive(unsigned exception)
{
    uint32_t id=0;
    IlParser parser={0};
    unsigned len=0;
    WifiLink_Poll();
    usart.ISR=USART_ISR_TXE_TXFNF;
    for(unsigned i=0;usart.CR1&USART_CR1_TXEIE_TXFNFIE;++i) {
        assert(i<IL_WIRE_MAX);
        USART3_IRQHandler();
        len=il_feed(&parser,usart.TDR,IL_REPLY,&id);
    }
    assert(len && id==0x12347e7dU);
    if(exception)assert(len==9 && (parser.buf[12]&0x80) && parser.buf[13]==exception);
    else assert(!(parser.buf[12]&0x80));
}
int main(void)
{
    uint8_t read[]={0,1,0,0,0,6,1,3,0,0,0,3};
    uint8_t cmd[]={0,2,0,0,0,3,1,0x41,9};
    WifiLink_Init();
    assert(usart.CR1&USART_CR1_RXNEIE_RXFNEIE);
    send_request(read,12); now+=251; WifiLink_Poll();
    assert(!calls && !(usart.CR1&USART_CR1_TXEIE_TXFNFIE));
    usart.ISR=USART_ISR_ORE; USART3_IRQHandler(); WifiLink_Poll();
    send_request(read,12); receive(0); assert(calls==1);
    send_request(cmd,9); receive(6); assert(calls==1);
    image.active_slot=1; image.run_state=2;
    send_request(cmd,9); receive(6); assert(calls==1);
    image.run_state=0;
    send_request(cmd,9); receive(0); assert(calls==2);
    cmd[8]=11; send_request(cmd,9); receive(1); assert(calls==2);
    cmd[8]=10; send_request(cmd,9); receive(0); assert(calls==3);
    read[7]=6; read[9]=2;
    send_request(read,12); receive(1); assert(calls==3);
    read[9]=5; send_request(read,12); receive(0); assert(calls==4);
    read[8]=4; read[9]=0; send_request(read,12); receive(0); assert(calls==5);
    cmd[7]=0x42U; cmd[8]=1; send_request(cmd,9); receive(0); assert(calls==6);
    puts("PASS USART3 interrupt, dispatch, no image, busy, forbidden, stale, recovery");
}
