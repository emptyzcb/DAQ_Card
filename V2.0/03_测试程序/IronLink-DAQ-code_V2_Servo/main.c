/*
 * IronLink-DAQ V2. STM32H743VI, reset HSI = 64 MHz.
 * UNLOADED PWM CHECK ONLY: 0-100% duty, NOT servo pulses. Unplug all servos.
 * No application, modem, motor, relay, storage or network code.
 */
#include "stm32h7xx.h"
#include "capture.h"

#define PIN_MASK ((1U<<7)|(1U<<6)|(1U<<0)|(1U<<1))
#define STAMP 0x53525634U

volatile struct {
    uint32_t magic, frames, cycles, phase, last_target, overrun;
    Capture channel[4];
} g_servo;
static const unsigned pins[4] = {7, 6, 0, 1};

static void led(uint32_t on)
{
    GPIOC->BSRR = on ? GPIO_BSRR_BS13 : GPIO_BSRR_BR13;
}

static void init_gpio(void)
{
    unsigned i;
    RCC->AHB4ENR |= RCC_AHB4ENR_GPIOAEN | RCC_AHB4ENR_GPIOCEN;
    (void)RCC->AHB4ENR;
    GPIOC->BSRR = GPIO_BSRR_BR13;
    GPIOC->OTYPER &= ~GPIO_OTYPER_OT13;
    GPIOC->MODER = (GPIOC->MODER & ~GPIO_MODER_MODE13) | GPIO_MODER_MODE13_0;
    GPIOA->BSRR = PIN_MASK << 16;
    GPIOA->OTYPER &= ~PIN_MASK;
    for (i=0; i<4; ++i) {
        unsigned b = pins[i]*2U;
        unsigned af = i < 2U ? 9U : 2U;
        GPIOA->PUPDR = (GPIOA->PUPDR & ~(3UL<<b)) | (2UL<<b);
        GPIOA->MODER = (GPIOA->MODER & ~(3UL<<b)) | (1UL<<b);
        GPIOA->AFR[0] = (GPIOA->AFR[0] & ~(15UL<<(2*b))) | (af<<(2*b));
    }
}

static void prepare(TIM_TypeDef *tim, unsigned dual)
{
    /* Start low. Channel enable must not depend on the initial duty. */
    tim->CR1 = TIM_CR1_ARPE;
    tim->PSC = 63U;
    tim->ARR = PWM_FRAME_US-1U;
    tim->CCMR1 = TIM_CCMR1_OC1PE | TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1M_2;
    tim->CCR1 = 0;
    if (dual) {
        tim->CCMR1 |= TIM_CCMR1_OC2PE | TIM_CCMR1_OC2M_1 | TIM_CCMR1_OC2M_2;
        tim->CCR2 = 0;
    }
    tim->EGR = TIM_EGR_UG;
    tim->SR = 0;
    tim->CCER = TIM_CCER_CC1E | (dual ? TIM_CCER_CC2E : 0U);
}

static void connect_pwm(void)
{
    unsigned i, value = GPIOA->MODER;
    for (i=0; i<4; ++i) {
        unsigned b = pins[i]*2U;
        value = (value & ~(3UL<<b)) | (2UL<<b);
    }
    GPIOA->MODER = value;
}

/* Check GPIO input levels across each frame. At 0% and 100% there are
 * no edges, so an edge counter cannot confirm the two DC plateaus. */
static void sample_frame(unsigned width)
{
    unsigned i, t, count = 0;
    unsigned high[4] = {0}, bad[4] = {0};
    for (t = SAMPLE_US/2U; t < PWM_FRAME_US; t += SAMPLE_US) {
        unsigned pos, level;
        while ((pos = TIM5->CNT) < t && !(TIM5->SR & TIM_SR_UIF)) {}
        level = GPIOA->IDR;
        if ((TIM5->SR & TIM_SR_UIF) || pos > t + 20U) {
            ++g_servo.overrun;
            break;
        }
        for (i = 0; i < 4; ++i) {
            unsigned bit = (level >> pins[i]) & 1U;
            high[i] += bit;
            bad[i] += wrong_level(pos, width, bit);
        }
        ++count;
    }
    for (i = 0; i < 4; ++i)
        record_frame(&g_servo.channel[i], width, high[i], count, bad[i]);
}

static void run_test(void)
{
    unsigned phase = 0, width = 0;
    prepare(TIM14, 0); /* PA7 AF9 CH1 */
    prepare(TIM13, 0); /* PA6 AF9 CH1 */
    prepare(TIM5, 1);  /* PA0/PA1 AF2 CH1/CH2 */
    connect_pwm();
    TIM5->SR = 0;
    (void)TIM5->SR;
    TIM14->CR1 |= TIM_CR1_CEN;
    TIM13->CR1 |= TIM_CR1_CEN;
    TIM5->CR1 |= TIM_CR1_CEN;
    for (;;) {
        unsigned next = phase + 1U, queued;
        if (next == BREATH_FRAMES) next = 0;
        queued = pulse_us(next);
        /* TIM5 starts last. After its overflow, all active compares
         * are loaded. Write only the preloads for the following frame. */
        while (!(TIM5->SR & TIM_SR_UIF)) {}
        TIM5->SR = 0;
        TIM14->CCR1 = queued;
        TIM13->CCR1 = queued;
        TIM5->CCR1 = queued;
        TIM5->CCR2 = queued;
        led((g_servo.frames >> 3) & 1U);
        sample_frame(width);
        g_servo.phase = phase;
        g_servo.last_target = width;
        ++g_servo.frames;
        if (next == 0) ++g_servo.cycles;
        phase = next;
        width = queued;
    }
}

int main(void)
{
    g_servo.magic = STAMP;
    init_gpio();
    RCC->APB1LENR |= RCC_APB1LENR_TIM2EN | RCC_APB1LENR_TIM5EN |
                     RCC_APB1LENR_TIM13EN | RCC_APB1LENR_TIM14EN;
    (void)RCC->APB1LENR;
    TIM2->PSC = 63U;
    TIM2->ARR = 0xffffffffUL;
    TIM2->EGR = TIM_EGR_UG;
    TIM2->CR1 = TIM_CR1_CEN;
    while (TIM2->CNT < 2000000U) led(TIM2->CNT & 0x80000U);
    run_test();
    return 0;
}
