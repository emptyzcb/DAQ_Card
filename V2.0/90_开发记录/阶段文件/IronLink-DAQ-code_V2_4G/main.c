/* IronLink-DAQ V2 / STM32H743VIT6. HSI 64 MHz at reset, no HSE or PLL.
 * Only PC10/11/12/13 and PA2 are configured. No application outputs or Flash writes.
 */
#include "stm32h7xx.h"
#include "at_test.h"

#define HSI_HZ 64000000UL
#define BAUD 115200UL
#define RX_MASK 511U
static volatile uint32_t ticks;
static volatile uint16_t head, tail;
static volatile uint8_t dropped;
static uint8_t rx[RX_MASK+1U];
/* SWD readback of the MCU pads, not a measurement at the far end of TXB1. */
volatile struct {
    uint32_t key_high_ms, rx_low_ms, tx_complete, tx_low_seen;
} g_pads;

void SysTick_Handler(void)
{
    ++ticks;
    if (GPIOC->IDR & (1UL << 12)) ++g_pads.key_high_ms;
    if (!(GPIOC->IDR & (1UL << 11))) ++g_pads.rx_low_ms;
    GPIOC->BSRR = led_on(ticks, g_4g.status) ? GPIO_BSRR_BS13 : GPIO_BSRR_BR13;
}

uint32_t board_ms(void) { return ticks; }
/* This bench image must stay accessible via SWD even after a cold start. */
void board_idle(void) { __NOP(); }
void board_key(int pressed)
{
    GPIOC->BSRR = pressed ? GPIO_BSRR_BS12 : GPIO_BSRR_BR12;
}

/* Buffer replies while the independent debug UART prints. */
void UART4_IRQHandler(void)
{
    uint32_t sr = UART4->ISR;
    if (sr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)) {
        UART4->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
        dropped = 1;
    }
    if (sr & USART_ISR_RXNE_RXFNE) {
        uint8_t ch = (uint8_t)UART4->RDR;
        uint16_t next = (uint16_t)((head+1U) & RX_MASK);
        if (next == tail) dropped = 1;
        else { rx[head] = ch; __DMB(); head = next; }
    }
}

int board_read(void)
{
    int ch;
    if (dropped) {
        __disable_irq();
        tail = head;
        dropped = 0;
        __enable_irq();
        return -2;
    }
    if (tail == head) return -1;
    __DMB();
    ch = rx[tail];
    tail = (uint16_t)((tail+1U) & RX_MASK);
    return ch;
}

static int send_text(USART_TypeDef *uart, const char *s)
{
    uint32_t begin = ticks;
    while (*s) {
        while (!(uart->ISR & USART_ISR_TXE_TXFNF)) {
            if (ticks - begin >= 25U) return 0;
        }
        uart->TDR = (uint8_t)*s++;
    }
    return 1;
}

int board_write(const char *command)
{
    uint32_t start = ticks, low = 0;
    if (!send_text(UART4, command)) return 0;
    while (!(UART4->ISR & USART_ISR_TC)) {
        if (!(GPIOC->IDR & (1UL << 10))) low = 1U;
        if (ticks - start >= 10U) return 0;
    }
    ++g_pads.tx_complete;
    g_pads.tx_low_seen += low;
    return 1;
}
void board_log(const char *tag, const char *text)
{
    (void)send_text(USART2, tag);
    (void)send_text(USART2, text);
    (void)send_text(USART2, "\r\n");
}

static void serial_pin(GPIO_TypeDef *port, unsigned pin, unsigned af)
{
    unsigned shift = pin*2U, pos = (pin&7U)*4U;
    port->AFR[pin/8U] = (port->AFR[pin/8U] & ~(15UL<<pos)) | (af<<pos);
    port->OTYPER &= ~(1UL<<pin);
    port->OSPEEDR = (port->OSPEEDR & ~(3UL<<shift)) | (1UL<<shift);
    /* No MCU pull resistor on either TXB0104 channel. */
    port->PUPDR &= ~(3UL<<shift);
    port->MODER = (port->MODER & ~(3UL<<shift)) | (2UL<<shift);
}

int main(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOCEN;
    (void)RCC->AHB4ENR;
    GPIOC->BSRR = GPIO_BSRR_BR12 | GPIO_BSRR_BR13;
    GPIOC->OTYPER &= ~(GPIO_OTYPER_OT12 | GPIO_OTYPER_OT13);
    GPIOC->PUPDR &= ~(GPIO_PUPDR_PUPD12 | GPIO_PUPDR_PUPD13);
    GPIOC->MODER = (GPIOC->MODER & ~(GPIO_MODER_MODE12 | GPIO_MODER_MODE13))
                 | GPIO_MODER_MODE12_0 | GPIO_MODER_MODE13_0;

    RCC->D2CCIP2R &= ~RCC_D2CCIP2R_USART28SEL; /* D2PCLK1 at reset = HSI */
    RCC->APB1LENR |= RCC_APB1LENR_UART4EN | RCC_APB1LENR_USART2EN;
    (void)RCC->APB1LENR;
    serial_pin(GPIOA, 2U, 7U);      /* USART2 TX to CH340E */
    serial_pin(GPIOC, 10U, 8U);     /* MCU TX to modem RX */
    serial_pin(GPIOC, 11U, 8U);     /* MCU RX from modem TX */
    USART2->BRR = (HSI_HZ + BAUD/2U) / BAUD;
    USART2->CR1 = USART_CR1_TE | USART_CR1_UE;
    UART4->BRR = (HSI_HZ + BAUD/2U) / BAUD;
    UART4->CR1 = USART_CR1_RE | USART_CR1_TE | USART_CR1_UE | USART_CR1_RXNEIE_RXFNEIE;
    NVIC_SetPriority(UART4_IRQn, 2U);
    NVIC_EnableIRQ(UART4_IRQn);
    (void)SysTick_Config(HSI_HZ/1000UL);
    test_init();
    for (;;) test_cycle();
}
