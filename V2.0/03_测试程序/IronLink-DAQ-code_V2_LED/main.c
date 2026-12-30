/* IronLink-DAQ V2, STM32H743VIT6: LED1 on PC13 (pin 7), active high. */
#include "stm32h7xx.h"

/* Reset clock is HSI at 64 MHz. 250 ms fits in SysTick's 24-bit counter. */
#define TICKS_250_MS (64000000UL / 4UL)

static void wait_half_second(void)
{
    unsigned int i;
    for (i = 0; i < 2U; ++i) {
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U) {
            /* Poll only. No interrupts, HAL tick or RTOS. */
        }
    }
}

int main(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOCEN;
    (void)RCC->AHB4ENR;

    /* Preload high so the first visible state is ON. Only change PC13. */
    GPIOC->BSRR = GPIO_BSRR_BS13;
    GPIOC->OTYPER  &= ~GPIO_OTYPER_OT13;
    GPIOC->OSPEEDR &= ~GPIO_OSPEEDR_OSPEED13;
    GPIOC->PUPDR   &= ~GPIO_PUPDR_PUPD13;
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODE13) | GPIO_MODER_MODE13_0;

    SysTick->CTRL = 0U;
    SysTick->LOAD = TICKS_250_MS - 1UL;
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    for (;;) {
        wait_half_second();
        GPIOC->BSRR = GPIO_BSRR_BR13;
        wait_half_second();
        GPIOC->BSRR = GPIO_BSRR_BS13;
    }
}
