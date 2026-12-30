#pragma once
#include <stdint.h>
typedef struct { unsigned ISR,ICR,RQR,CR1,RDR,TDR; } FakeUsart;
extern FakeUsart usart;
#define USART3 (&usart)
#define USART_ISR_ORE 1U
#define USART_ISR_FE 2U
#define USART_ISR_NE 4U
#define USART_ISR_PE 8U
#define USART_ISR_RXNE_RXFNE 16U
#define USART_ISR_TXE_TXFNF 32U
#define USART_ICR_ORECF 1U
#define USART_ICR_FECF 2U
#define USART_ICR_NECF 4U
#define USART_ICR_PECF 8U
#define USART_RQR_RXFRQ 1U
#define USART_CR1_TXEIE_TXFNFIE 128U
#define USART_CR1_RXNEIE_RXFNEIE 64U
#define SET_BIT(v,b) ((v)|=(b))
#define CLEAR_BIT(v,b) ((v)&=~(b))
#define __DMB() ((void)0)
#define HAL_NVIC_SetPriority(a,b,c) ((void)0)
#define HAL_NVIC_EnableIRQ(a) ((void)0)
uint32_t HAL_GetTick(void);
