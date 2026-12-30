#include "../capture.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    unsigned n, t;
    Capture c = {0};
    assert(PWM_FRAME_US == 20000U && BREATH_FRAMES == 400U);
    assert(pulse_us(125) == 10000U && pulse_us(325) == 10000U);
    for (n = 0; n < 40U * BREATH_FRAMES; ++n) {
        unsigned phase = n % BREATH_FRAMES;
        unsigned us = pulse_us(n), next = pulse_us(n+1U);
        unsigned highs = 0;
        assert(us <= PWM_FRAME_US && us == pulse_us(phase));
        assert(us + pulse_us(n + 200U) == PWM_FRAME_US);
        if (phase < 50U) assert(us == 0U);
        if (phase >= 200U && phase < 250U) assert(us == PWM_FRAME_US);
        assert(phase < 200U ? next >= us : next <= us);
        assert(us + 210U >= next && next + 210U >= us);
        for (t = SAMPLE_US/2U; t < PWM_FRAME_US; t += SAMPLE_US) {
            highs += t < us;
            assert(!wrong_level(t, us, t < us));
        }
        record_frame(&c, us, highs, SAMPLE_COUNT, 0);
        assert(c.last_high == highs && c.samples == SAMPLE_COUNT);
    }
    assert(c.low_frames >= 2000U && c.high_frames == c.low_frames);
    assert(c.bad == 0U);
    assert(wrong_level(50, 0, 1) && wrong_level(19950, 20000, 0));
    assert(wrong_level(4950, 10000, 0) && wrong_level(15050, 10000, 1));
    assert(!wrong_level(10001, 10000, 1));
    n = c.low_frames;
    record_frame(&c, 0, 1, SAMPLE_COUNT, 1);
    record_frame(&c, 20000, SAMPLE_COUNT-1U, SAMPLE_COUNT-1U, 0);
    assert(c.low_frames == n && c.high_frames == n && c.bad == 1U);
    puts("PASS: 40 full sweeps, endpoints, continuity, symmetry and GPIO checks");
    return 0;
}
