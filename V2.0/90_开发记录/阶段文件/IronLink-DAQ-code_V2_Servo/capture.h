#ifndef SERVO_CAPTURE_H
#define SERVO_CAPTURE_H
#include <stdint.h>

#define PWM_FRAME_US     20000U
#define HOLD_FRAMES         50U  /* 1 second at each end */
#define RAMP_FRAMES        150U  /* 3 seconds each way */
#define HALF_CYCLE         (HOLD_FRAMES + RAMP_FRAMES)
#define BREATH_FRAMES      (2U * HALF_CYCLE)
#define SAMPLE_US          100U
#define SAMPLE_COUNT       (PWM_FRAME_US / SAMPLE_US)

/* Quarter-sine table, 75 intervals, scaled to half a 20 ms frame.
 * In PWM mode 1, CCR=0 stays low and CCR=ARR+1 stays high. */
static uint32_t pulse_us(unsigned frame)
{
    static const uint16_t quarter[76] = {
        0, 209, 419, 628, 837, 1045, 1253, 1461, 1668, 1874,
        2079, 2284, 2487, 2689, 2890, 3090, 3289, 3486, 3681, 3875,
        4067, 4258, 4446, 4633, 4818, 5000, 5180, 5358, 5534, 5707,
        5878, 6046, 6211, 6374, 6534, 6691, 6845, 6997, 7145, 7290,
        7431, 7570, 7705, 7837, 7965, 8090, 8211, 8329, 8443, 8554,
        8660, 8763, 8862, 8957, 9048, 9135, 9219, 9298, 9373, 9444,
        9511, 9573, 9632, 9686, 9736, 9781, 9823, 9860, 9893, 9921,
        9945, 9965, 9980, 9991, 9998, 10000
    };
    unsigned phase = frame % BREATH_FRAMES;
    unsigned n = phase % HALF_CYCLE;
    uint32_t width = 0;
    if (n >= HOLD_FRAMES) {
        n -= HOLD_FRAMES;
        width = n <= 75U ? 10000U - quarter[75U-n] : 10000U + quarter[n-75U];
    }
    return phase < HALF_CYCLE ? width : PWM_FRAME_US - width;
}

typedef struct {
    uint32_t low_frames, high_frames, last_high, samples, bad;
} Capture;

/* Ignore samples near a moving edge, allowing for timer start skew and
 * polling latency. DC endpoints have no moving edge. */
static unsigned wrong_level(unsigned t, unsigned width, unsigned high)
{
    unsigned distance = t > width ? t - width : width - t;
    if (width && width < PWM_FRAME_US && distance <= 10U) return 0;
    return high != (t < width);
}

static void record_frame(volatile Capture *c, unsigned width,
                         unsigned highs, unsigned count, unsigned bad)
{
    c->last_high = highs;
    c->samples = count;
    c->bad += bad;
    if (count != SAMPLE_COUNT || bad) return;
    if (width == 0U && highs == 0U) ++c->low_frames;
    if (width == PWM_FRAME_US && highs == count) ++c->high_frames;
}
#endif
