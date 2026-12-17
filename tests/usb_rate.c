/* SPDX-License-Identifier: GPL-3.0-only */
/* fm1/usb_rate.h: how clean a tone comes out, and whether the ring of usb.c stays half full by itself while the
 * computer takes exactly 44.1 frames a millisecond, whatever the FM-1's crystal does.
 *
 *     python3 tools/gen_usb_fir.py build/gen/usb_fir.h
 *     cc -O1 -Wall -Wextra -fsanitize=address,undefined -Ibuild/gen tests/usb_rate.c -lm -o build/usb_rate_test && ./build/usb_rate_test */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "../fm1/usb_rate.h"
#define TGT 232
static int bad;
static void need(int ok, const char *what) { if (!ok) { printf("usb_rate: %s\n", what); bad = 1; } }

/* a tone through it at a fixed rate: the level it comes out with, and what else is there (dB) */
static void tone(double hz, double *gain, double *rest)
{
    static double y[70000];
    int32_t in[64], out[64];
    double ss = 0, sc = 0, cc = 0, ys = 0, yc = 0, e = 0, p = 0, a, b, d, w, step = 1.0 + ur.more / 4294967296.0;
    uint32_t i, j, k, n = 0, t = 0;
    usb_rate_start();
    while (n < 66000u) {
        for (j = 0; j < 32u; j++, t++)
            in[2 * j] = in[2 * j + 1] = (int32_t)lrint(6000000.0 * sin(2 * M_PI * hz / 44117.647 * t));
        k = usb_rate_run(in, 32, out);
        need(k == 32u || k == 31u, "a block gives 31 or 32 frames");
        for (j = 0; j < k; j++) {
            need(out[2 * j] == out[2 * j + 1], "left and right alike");
            y[n++] = out[2 * j];
        }
    }
    w = 2 * M_PI * hz / 44117.647 * step;
    for (i = 1000; i < 66000u; i++) {
        double s = sin(w * i), c = cos(w * i);
        ss += s * s; sc += s * c; cc += c * c; ys += y[i] * s; yc += y[i] * c;
    }
    d = ss * cc - sc * sc; a = (ys * cc - yc * sc) / d; b = (yc * ss - ys * sc) / d;
    for (i = 1000; i < 66000u; i++) {
        double v = a * sin(w * i) + b * cos(w * i);
        e += (y[i] - v) * (y[i] - v); p += v * v;
    }
    *gain = 20 * log10(sqrt(a * a + b * b) / 6000000.0);
    *rest = 10 * log10(e / p);
}

/* minutes of it: renders every 128 frames of the FM-1's clock, packets on the computer's milliseconds, taken when
 * the 2 kHz poll next looks; ppm: the crystal, from the 44,117.647 */
static void run(double ppm, double secs)
{
    double fs = 44117.647 * (1 + ppm * 1e-6), t = 0, poll = 0.0002, ms = 0, fill = TGT, pushed = 0, t60 = 0, p60 = 0, lo = 1e9, hi = -1e9;
    uint32_t acc = 0;
    int32_t in[64] = {0}, out[64], b;
    double by, by_lo = 1, by_hi = -1;
    usb_rate_start();
    while (t < secs) {
        double next = t + 128.0 / fs;
        usb_rate_fill((int32_t)fill - TGT);
        if (t > 60) {
            if (t60 == 0) { t60 = t; p60 = pushed; }
            if (fill < lo) lo = fill;
            if (fill > hi) hi = fill;
            by = ((double)ur.more - UR_BASE) / 4294967296.0;
            if (by < by_lo) by_lo = by;
            if (by > by_hi) by_hi = by;
        }
        while (poll < next) {                 /* 2 kHz of the FM-1's clock */
            if (poll >= ms) {
                uint32_t n = 44;
                acc += 100; if (acc >= 1000) { acc -= 1000; n++; }
                fill -= n; ms += 0.001;
            }
            poll += 0.0005 / (1 + ppm * 1e-6);
        }
        for (b = 0; b < 4; b++) {
            uint32_t k = usb_rate_run(in, 32, out);
            fill += k; pushed += k;
        }
        t = next;
    }
    printf("  crystal %+4.0f ppm: %.0f to %.0f frames in hand, %.3f frames/s made, steering %+.1f to %+.1f ppm\n",
           ppm, lo, hi, (pushed - p60) / (t - t60), by_lo * 1e6, by_hi * 1e6);
    need(lo > TGT - 60 && hi < TGT + 60, "the ring stays near its target");
    need(fabs((pushed - p60) / (t - t60) - 44100.0) < 0.5, "44,100 frames a second come out");
    need(by_hi - by_lo < 100e-6, "the steering stays small");   /* (0.17 cent) */
}
/* the loudest there is, left against right: no sum overflows (-fsanitize), nothing turns over */
static void loud(void)
{
    int32_t in[64], out[64];
    uint32_t i, j, k;
    usb_rate_start();
    for (i = 0; i < 20000u; i++) {
        for (j = 0; j < 32u; j++) {
            int32_t v = (i / 500u & 1u ? (int32_t)(j * 7919u + i) : (int32_t)(i * 32u + j) / 45) & 1 ? 8388607 : -8388608;
            in[2 * j] = v;
            in[2 * j + 1] = -v;
        }
        k = usb_rate_run(in, 32, out);
        for (j = 0; j < 2 * k; j++)
            need(abs(out[j]) < 3 * 8388608, "a loud sound stays within bounds");
    }
    for (j = 0; j < 64u; j++)
        in[j] = 8388607;
    for (i = 0; i < 2000u; i++)
        usb_rate_run(in, 32, out);
    need(abs(out[0] - 8388352) < 2048, "a steady level comes out as it went in");
}
int main(void)
{
    static const double HZ[] = {100, 1000, 5000, 10000, 15000, 18000};
    uint32_t i;
    for (i = 0; i < 6; i++) {
        double g, r;
        tone(HZ[i], &g, &r);
        printf("  %5.0f Hz: level %+.3f dB, everything else %.1f dB\n", HZ[i], g, r);
        need(fabs(g) < 0.1, "the level stays");
        need(r < -76, "the tone stays clean");   /* (it falls with the sound: the factors have 14 bits) */
    }
    loud();
    run(0, 300); run(51, 300); run(-100, 300); run(150, 300);
    usb_rate_start(); run(51, 1200);
    if (!bad) printf("usb_rate: ok\n");
    return bad;
}
