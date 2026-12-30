/* IronLink-DAQ V2 / STM32H743VIT6. LED1: PC13, active high.
 * Reset: one long light. Repeated short pulses after the gap:
 * 2 = running on HSE, 3 = HSE startup timeout, 4 = switch timeout,
 * 5 = HSE lost. No PLL, HAL, RTOS or external I/O except LED1.
 */
#include "stm32h7xx.h"

#define HSI_HZ 64000000UL
#define HSE_HZ 25000000UL
#define HSE_TIMEOUT_MS 100U   /* Same as the V2 firmware HSE_STARTUP_TIMEOUT. */

enum { HSE_OK = 2, START_TIMEOUT, SWITCH_TIMEOUT, CLOCK_LOST };
volatile uint32_t led_code;
volatile uint32_t hse_ready_ms;
static volatile uint32_t clock_lost;

static void tick_init(uint32_t hz)
{
    SystemCoreClock = hz;
    SysTick->CTRL = 0U;
    SysTick->LOAD = hz / 1000U - 1U;
    SysTick->VAL = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

static void delay_ms(uint32_t ms)
{
    while (ms != 0U) {
        if ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) != 0U) {
            --ms;
        }
    }
}

/* CSS switches the CPU back to HSI on HSE loss. Latch the fault until reset. */
void NMI_Handler(void)
{
    if ((RCC->CIFR & RCC_CIFR_HSECSSF) != 0U) {
        RCC->CICR = RCC_CICR_HSECSSC;
        clock_lost = 1U;
        __DSB();
    }
}

static uint32_t probe_hse(void)
{
    uint32_t elapsed;
    /* HSI stays enabled. Use the crystal circuit, not bypass mode. */
    RCC->CR &= ~RCC_CR_HSEBYP;
    RCC->CR |= RCC_CR_HSEON;
    while ((RCC->CR & RCC_CR_HSERDY) == 0U) {
        if (hse_ready_ms >= HSE_TIMEOUT_MS) {
            RCC->CR &= ~RCC_CR_HSEON;
            return START_TIMEOUT;
        }
        delay_ms(1U);
        ++hse_ready_ms;
    }

    RCC->CR |= RCC_CR_CSSHSEON;
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSE;
    for (elapsed = 0U; elapsed < 100U; ++elapsed) {
        if (clock_lost != 0U) {
            return CLOCK_LOST;
        }
        if ((RCC->CFGR & RCC_CFGR_SWS) == RCC_CFGR_SWS_HSE) {
            tick_init(HSE_HZ);
            return HSE_OK;
        }
        delay_ms(1U);
    }
    /* Cancel a pending switch so a late HSE cannot mask the timeout. */
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
    return SWITCH_TIMEOUT;
}

static void report_once(void)
{
    uint32_t i;
    if (clock_lost != 0U || (led_code == HSE_OK &&
        ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSE ||
         (RCC->CR & RCC_CR_HSERDY) == 0U))) {
        led_code = CLOCK_LOST;
        RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_HSI;
        tick_init(HSI_HZ);
    }
    for (i = 0U; i < led_code; ++i) {
        GPIOC->BSRR = GPIO_BSRR_BS13;
        delay_ms(160U);
        GPIOC->BSRR = GPIO_BSRR_BR13;
        delay_ms(160U);
    }
    delay_ms(1200U);
}

int main(void)
{
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOCEN;
    (void)RCC->AHB4ENR;
    GPIOC->BSRR = GPIO_BSRR_BS13;
    GPIOC->OTYPER  &= ~GPIO_OTYPER_OT13;
    GPIOC->OSPEEDR &= ~GPIO_OSPEEDR_OSPEED13;
    GPIOC->PUPDR   &= ~GPIO_PUPDR_PUPD13;
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODE13) | GPIO_MODER_MODE13_0;

    SCB->VTOR = FLASH_BASE;  /* Keep the CSS NMI vector in this image. */
    __DSB();
    __ISB();
    tick_init(HSI_HZ);
    led_code = probe_hse();
    delay_ms(750U);
    GPIOC->BSRR = GPIO_BSRR_BR13;
    delay_ms(1000U);
    for (;;) {
        report_once();
    }
}
