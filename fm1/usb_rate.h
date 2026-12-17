/* SPDX-License-Identifier: GPL-3.0-only */
/* The recording over USB at an even 44,100 frames a second of the computer's clock.
 *
 * The FM-1's sound runs at 44,117.6 (its divider) and some ppm of its crystal: 44,119.9 on Mika's. Sent as it is, a
 * program that records from the FM-1 and plays through something else (Ableton Live and the Mac's speakers) gets
 * 20 frames a second too many and throws 29 ms away every minute. So the sound is read here a little faster than
 * it is made, between the samples (USB_FIR, a windowed sinc), and the ring of usb.c says how much faster: USB
 * takes 44.1 frames each of the computer's milliseconds, and a ring that stays as full as it was is being filled
 * just as fast. The steering is slow (seconds) and less than 100 ppm: a sixth of a cent, not to be heard.
 *
 * Whole numbers and 32-bit products only: there is no float in this build, and 64-bit products among loads are what
 * the chip gets wrong now and then (felucca-bsp docs/CPU.md). tests/usb_rate.c runs it on the computer.
 *
 * usb_rate_start: the recording (re)starts. usb_rate_fill: before each half of 128 frames is rendered, how far the
 * ring is over its target. usb_rate_run: n frames in (24-bit, L R), n or n - 1 out; returns how many. */
#include "usb_fir.h"
#define UR_H 32u                          /* the last samples, written twice so that a window never wraps */
#define UR_BASE 1718678                   /* 44,117.647 against 44,100: 0.00040016 of 2^32 */
#define UR_LIMIT 1288490                  /* 300 ppm (less than UR_BASE: it is always read faster, never slower) */
_Static_assert(UR_H >= UF_TAPS && (UR_H & (UR_H - 1u)) == 0, "the history holds a window");
static struct {
    int32_t l[2u * UR_H], r[2u * UR_H];   /* 16-bit samples */
    uint32_t w;                           /* samples written */
    uint32_t at;                          /* the next frame's place between two samples, of 2^32 */
    uint32_t more;                        /* ... and how much it moves on with each frame */
    uint32_t skip;                        /* it moved past a whole sample: the next one gives no frame */
    int32_t fill;                         /* the ring's distance from its target, smoothed over 0.4 s (frames x 65536) */
    int32_t sum;                          /* what the steering has learnt of the crystal (as more, x 256) */
} ur = {.more = UR_BASE};
static void usb_rate_start(void)          /* (what was learnt of the crystal stays) */
{
    uint32_t i;
    for (i = 0; i < 2u * UR_H; i++)
        ur.l[i] = ur.r[i] = 0;
    ur.w = ur.at = ur.skip = 0;
    ur.fill = 0;
}
static int32_t ur_clamp(int32_t v, int32_t m) { return v > m ? m : v < -m ? -m : v; }
static void usb_rate_fill(int32_t off)    /* every 2.9 ms; settles in about 12 s */
{
    ur.fill += (ur_clamp(off, 1000) * 65536 - ur.fill) / 128;
    ur.sum = ur_clamp(ur.sum + ur.fill / 128, UR_LIMIT * 256);
    ur.more = (uint32_t)(UR_BASE + ur_clamp(ur.sum / 256 + ur.fill / 4, UR_LIMIT));
}
static int32_t ur_16(int32_t v)           /* 24 bits to 16, rounded */
{
    v = (v + 128) >> 8;
    return v > 32767 ? 32767 : v < -32768 ? -32768 : v;
}
static __attribute__((noinline)) uint32_t usb_rate_run(const int32_t *in, uint32_t n, int32_t *out)
{
    uint32_t i, j, k = 0;
    for (i = 0; i < n; i++) {
        uint32_t s = ur.w++ & (UR_H - 1u), was = ur.at;
        const int32_t *a, *b, *x, *y;
        int32_t f, l = 0, r = 0;
        ur.l[s] = ur.l[s + UR_H] = ur_16(in[2u * i]);
        ur.r[s] = ur.r[s + UR_H] = ur_16(in[2u * i + 1u]);
        if (ur.skip) {
            ur.skip = 0;
            continue;
        }
        a = USB_FIR[was >> (32u - UF_BITS)];          /* the row before the place, and the one after */
        b = a + UF_TAPS;
        f = (int32_t)(was << UF_BITS >> 18);          /* 14 bits between them */
        s = (ur.w - UF_TAPS) & (UR_H - 1u);
        x = &ur.l[s];
        y = &ur.r[s];
        for (j = UF_TAPS / 4u; j; j--, a += 4, b += 4, x += 4, y += 4) {
#define UR_TAP(q) { int32_t c = (a[q] + ((b[q] - a[q]) * f >> 14) + 128) >> 8; l += c * x[q]; r += c * y[q]; }
            UR_TAP(0) UR_TAP(1) UR_TAP(2) UR_TAP(3)
#undef UR_TAP
        }
        out[2u * k] = l >> 6;                         /* 14 bits of factor down to 24-bit sound */
        out[2u * k + 1u] = r >> 6;
        k++;
        ur.at = was + ur.more;
        ur.skip = ur.at < was;
    }
    return k;
}
