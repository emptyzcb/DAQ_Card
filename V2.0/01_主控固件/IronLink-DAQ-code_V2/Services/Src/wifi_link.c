/* USART3 interrupts move bytes only. All Modbus dispatch stays serialized
 * in the Ethernet service task, including when the wired link is absent. */
#include "stm32h7xx_hal.h"
#include "wifi_link.h"
#include "wifi_frame.h"
#include "Task_eth.h"
#include "io_config_storage.h"

#define RX_MASK 1023U
#define RX_ERRORS (USART_ISR_ORE|USART_ISR_FE|USART_ISR_NE|USART_ISR_PE)
#define CLEAR_ERRORS (USART_ICR_ORECF|USART_ICR_FECF|USART_ICR_NECF|USART_ICR_PECF)
static uint8_t rx[RX_MASK+1U], tx[IL_WIRE_MAX], response[IL_MAX];
static volatile unsigned head, tail, sent, total, errors;
static IlParser decoder;
static volatile uint32_t queued_at;
static uint32_t frame_at;

void WifiLink_Init(void)
{
    USART3->ICR=CLEAR_ERRORS;
    USART3->RQR=USART_RQR_RXFRQ;
    HAL_NVIC_SetPriority(USART3_IRQn,7U,0U);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
    SET_BIT(USART3->CR1,USART_CR1_RXNEIE_RXFNEIE);
}

void USART3_IRQHandler(void)
{
    uint32_t status=USART3->ISR;
    if(status & RX_ERRORS) {
        USART3->ICR=CLEAR_ERRORS;
        USART3->RQR=USART_RQR_RXFRQ;
        ++errors;
    } else if(status & USART_ISR_RXNE_RXFNE) {
        uint8_t byte=(uint8_t)USART3->RDR;
        unsigned next=(head+1U)&RX_MASK;
        if(next!=tail) {
            if(head==tail) queued_at=HAL_GetTick();
            rx[head]=byte; __DMB(); head=next;
        }
        else ++errors;
    }
    if((status & USART_ISR_TXE_TXFNF) && (USART3->CR1 & USART_CR1_TXEIE_TXFNFIE)) {
        if(sent<total) USART3->TDR=tx[sent++];
        if(sent==total) CLEAR_BIT(USART3->CR1,USART_CR1_TXEIE_TXFNFIE);
    }
}

static unsigned dispatch(const uint8_t *p, unsigned n)
{
    unsigned len;
    uint8_t exception=1U;
    if(il_read(p,n) || il_control(p,n)) {
        if(p[7]==0x41U && p[8]==9U) {
            IO_CONFIG_Info info;
            if(!IO_CONFIG_GetInfo(&info) || info.active_slot<1U || info.active_slot>2U ||
               info.run_state==2U) {
                exception=6U;
                goto reject;
            }
        }
        len=AppTask_HandleTcpAdu(p,(uint16_t)n,response,sizeof response);
        if(len) return len;
        exception=4U;
    }
reject:
    memcpy(response,p,8);
    il_put16(response+4,3U);
    response[7]|=0x80;
    response[8]=exception;
    return 9U;
}

void WifiLink_Poll(void)
{
    static unsigned last_error;
    unsigned budget=RX_MASK;
    if(USART3->CR1 & USART_CR1_TXEIE_TXFNFIE) return;
    /* Never execute a stale request after a long flash operation or boot wait. */
    if(last_error!=errors || (tail!=head && (uint32_t)(HAL_GetTick()-queued_at)>250U)) {
        last_error=errors;
        tail=head;
        memset(&decoder,0,sizeof decoder);
        return;
    }
    while(tail!=head && budget--) {
        uint32_t seq=0;
        unsigned length;
        uint8_t b;
        if(last_error!=errors) {
            last_error=errors;
            tail=head;
            memset(&decoder,0,sizeof decoder);
            return;
        }
        __DMB();
        b=rx[tail];
        tail=(tail+1U)&RX_MASK;
        if(decoder.active && !decoder.used && b!=0x7eU) frame_at=queued_at;
        length=il_feed(&decoder,b,IL_REQUEST,&seq);
        if(length) {
            if(last_error!=errors || (uint32_t)(HAL_GetTick()-frame_at)>250U) return;
            length=dispatch(decoder.buf+5,length);
            sent=0U;
            total=il_pack(IL_REPLY,seq,response,length,tx);
            __DMB();
            SET_BIT(USART3->CR1,USART_CR1_TXEIE_TXFNFIE);
            return;
        }
    }
}
