/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal (fm1-base lib/sense.c, lib/touch.c: the way a press is read, its thresholds and
 *   its scales, measured and tuned by playing: Velo, MONK-1, CTL-1)
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments (Felucca keytouch.c: the integer logarithm)
 * Copyright (C) 2026 Mikato (orrery: cut down to the strength of a press, in integers) */
/* How hard a key was struck, with no change to the hardware. Under each key is a carbon pill: the harder it is
 * pressed, the lower its resistance. The scan (felucca-bsp fm1_input.h) reads it through the converter: every key
 * of the two lower rows (F3 .. C5) about every 3 ms, from the first touch on every other time with its row driven,
 * which spreads the range where playing happens. The seven top keys (C#5 .. G5) have no converter of their own;
 * they are read through their LED line, more coarsely.
 *
 * That a key is down or up is still the plain contact's to say: this only adds the strength. And only once the keys
 * have shown that they can be read (touch_reads): until one of the lower keys, or of the top ones, has read inside
 * the scale, they all play at TOUCH_FIXED and at once, as they always did. On a unit that reads, that is the first
 * press; on one that does not, for good.
 *
 * touch_sample and touch_probe run in the scan's interrupt; the rest in the main loop. Nothing here knows the
 * hardware: the tests feed it readings. */
#define TOUCH_FIXED 100u                  /* a press with no reading: what every key was before */
#define TOUCH_OPEN 900u                   /* below: the pill has begun to conduct (1023: open) */
#define TOUCH_SEATED 400u                 /* below: it sits */
#define TOUCH_LIFTED 600u                 /* above, twice running: it is open again */
#define TOUCH_BASE 185                    /* a driven reading with no resistance: the diode and the column's driver */
#define TOUCH_FIRM 530                    /* a driven reading this low is as hard as it gets, */
#define TOUCH_LIGHT 896                   /* ... this high as light */
#define TOUCH_TOP 43u                     /* the top keys: how far a firm press lifts the line above its rest */
#define TOUCH_TOP0 20u                    /* the first of them */

static volatile struct {
    uint16_t v, d;                        /* the last plain reading; the lowest driven one since the touch */
    uint8_t dn, up;                       /* driven readings since the touch; readings running above LIFTED */
    uint8_t down, set;                    /* touched; its strength is settled */
    uint16_t base16, peak;                /* a top key: the line's rest (x 16); how far above it since the press */
} touch[NKEYS];
static volatile uint8_t touch_reads[2];    /* the lower keys (0), the top ones (1): a press has read inside the scale */
#define TOUCH_TOP_READS 10u               /* the top keys: a rise this far is a reading, not the line's noise */

static void touch_init(void)
{
    uint32_t k;
    touch_reads[0] = touch_reads[1] = 0;
    for (k = 0; k < NKEYS; k++) {
        touch[k].v = 1023;
        touch[k].down = touch[k].set = touch[k].dn = touch[k].up = 0;
        touch[k].base16 = touch[k].peak = 0;
    }
}

/* the scan asks: read key k driven next time? (every other reading, from its touch on) */
static int touch_drive(uint32_t k) { return k < NKEYS && touch[k].down == 2u; }
static int touch_is_down(uint32_t k) { return k < NKEYS && touch[k].down != 0u; }

/* the strength is the lowest driven reading of the first ones after the touch, once the pill sits: a reading that
 * catches the key still falling is too high, never too low. Two of them, or four while it still reads as barely
 * touched: that may be a key that has not landed yet */
static void touch_settle(uint32_t k)
{
    if (!touch[k].set && touch[k].v < TOUCH_SEATED && touch[k].dn >= (touch[k].d < TOUCH_LIGHT ? 2u : 4u)) {
        touch[k].set = 1;
        if (touch[k].d < TOUCH_LIGHT)
            touch_reads[0] = 1;
    }
}

/* a reading of a key of the lower rows (interrupt) */
static void touch_sample(uint32_t k, uint32_t v, uint32_t driven)
{
    if (k >= NKEYS)
        return;
    if (driven) {
        if (!touch[k].down)
            return;                       /* (let go meanwhile) */
        touch[k].down = 1;                /* the next one plain */
        if (touch[k].set)
            return;
        if (!touch[k].dn || v < touch[k].d)
            touch[k].d = (uint16_t)v;
        if (touch[k].dn < 255u)
            touch[k].dn++;
        touch_settle(k);
        return;
    }
    touch[k].v = (uint16_t)v;
    if (!touch[k].down) {
        if (v >= TOUCH_OPEN)
            return;
        touch[k].dn = touch[k].set = touch[k].up = 0;   /* a new touch */
        touch[k].d = 1023;
    } else if (v < TOUCH_LIFTED) {
        touch[k].up = 0;
    } else if (++touch[k].up >= 2u && (touch[k].set || v >= TOUCH_OPEN)) {
        touch[k].down = 0;                /* open (what it read is kept until the next touch: a quick tap) */
        return;
    }
    touch[k].down = 2;                    /* the next one driven */
    touch_settle(k);
}

/* a reading of a top key's line, and whether the contact is closed (interrupt) */
static void touch_probe(uint32_t k, uint32_t v, uint32_t pressed)
{
    uint32_t b;
    if (k >= NKEYS)
        return;
    b = touch[k].base16 ? touch[k].base16 : v << 4;
    if (!pressed) {
        touch[k].down = touch[k].dn = 0;
        touch[k].base16 = (uint16_t)(b + (uint32_t)(((int32_t)(v << 4) - (int32_t)b) / 8));
        return;
    }
    if (!touch[k].down) {
        touch[k].down = 1;
        touch[k].peak = 0;
    }
    if (v > b >> 4 && v - (b >> 4) > touch[k].peak)
        touch[k].peak = (uint16_t)(v - (b >> 4));
    if (touch[k].dn < 255u)
        touch[k].dn++;
    if (touch[k].dn >= 2u && touch[k].peak >= TOUCH_TOP_READS)
        touch_reads[1] = 1;
}

/* log2(x) in Q12, x > 0 (within 0.006) */
static int32_t touch_lg12(uint32_t x)
{
    uint32_t n = 0, f;
    while (x >> (n + 1u))
        n++;
    f = (n >= 16u ? x >> (n - 16u) : x << (16u - n)) & 0xFFFFu;
    f += (((f * (65536u - f)) >> 16) * 22487u) >> 16;
    return (int32_t)(n << 12) + (int32_t)(f >> 4);
}

/* x = 0 (lightest) .. 1024 (hardest) through a curve of 33 points */
static uint32_t touch_curve(const uint8_t *c, int32_t x)
{
    uint32_t i, f;
    x = x < 0 ? 0 : x > 1024 ? 1024 : x;
    i = (uint32_t)x >> 5;
    f = (uint32_t)x & 31u;
    return i >= 32u ? c[32] : c[i] + (((uint32_t)(c[i + 1u] - c[i]) * f + 16u) >> 5);
}

/* The strength (1 .. 127) of key k's press, 0: not settled yet. late: waited long enough, whatever there is.
 * The resistance falls as a power of the force, so its logarithm is the scale. The curves are flatter than CTL-1's
 * (1 + 126 x^0.7 and x^2.4): there regular playing came out around 60, and the sounds here are made for keys that
 * always played 100; this puts it around 90. And they end at 24, not at 1: the lightest presses read alike (the
 * pill barely conducts, and keys differ most there), and a note that was played is to be heard */
static uint32_t touch_strength(uint32_t k, int late)
{
    /* 24 + 103 x^0.5, 24 + 103 x^1.5 */
    static const uint8_t KEYS[33] = {24, 42, 50, 56, 60, 65, 69, 72, 76, 79, 82, 84, 87, 90, 92, 95, 97,
                                     99, 101, 103, 105, 107, 109, 111, 113, 115, 117, 119, 120, 122, 124, 125, 127};
    static const uint8_t TOP[33] = {24, 25, 26, 27, 29, 30, 32, 35, 37, 39, 42, 45, 48, 51, 54, 57, 60,
                                    64, 67, 71, 75, 79, 83, 87, 91, 95, 99, 104, 108, 113, 117, 122, 127};
    int32_t r, lo, hi;
    if (k >= NKEYS || !touch_reads[k >= TOUCH_TOP0])
        return TOUCH_FIXED;
    if (k >= TOUCH_TOP0) {
        if (touch[k].dn < 2u && !late)
            return 0;
        if (!touch[k].dn || !touch[k].peak)
            return late ? TOUCH_FIXED : 0;   /* (no reading at all: not "as light as can be") */
        return touch_curve(TOP, (int32_t)(touch[k].peak * 1024u / TOUCH_TOP));
    }
    if (!touch[k].set && !late)
        return 0;
    if (!touch[k].dn)
        return TOUCH_FIXED;
    r = (int32_t)touch[k].d - TOUCH_BASE;
    lo = touch_lg12((uint32_t)(TOUCH_FIRM - TOUCH_BASE));
    hi = touch_lg12((uint32_t)(TOUCH_LIGHT - TOUCH_BASE));
    return touch_curve(KEYS, (hi - touch_lg12((uint32_t)(r < 1 ? 1 : r))) * 1024 / (hi - lo));
}

/* the contact says key k is up: what it read is spent, the next press is read anew */
static void touch_forget(uint32_t k)
{
    if (k < NKEYS) {
        touch[k].dn = touch[k].set = 0;
        touch[k].d = 1023;
    }
}

/* the last presses as they were read, for tuning: a computer can ask for them (app.c, SysEx 09 70). Six bytes each:
 * the key, its strength, the driven readings it took (bit 6: settled; else the wait was over), the lowest of them
 * (or the top key's rise) in two sevens, how long it was waited for (ms) */
#define TOUCH_LOG 30u
static uint8_t touch_log[TOUCH_LOG][6], touch_logged;
static void touch_note(uint32_t k, uint32_t vel, uint32_t ms)
{
    uint8_t *e = touch_log[touch_logged % TOUCH_LOG];
    uint32_t d = k >= TOUCH_TOP0 ? touch[k].peak : touch[k].d, n = touch[k].dn;
    e[0] = (uint8_t)k;
    e[1] = (uint8_t)vel;
    e[2] = (uint8_t)((n > 63u ? 63u : n) | (touch[k].set ? 64u : 0u));
    e[3] = (uint8_t)(d >> 7 & 127u);
    e[4] = (uint8_t)(d & 127u);
    e[5] = (uint8_t)(ms > 127u ? 127u : ms);
    touch_logged = (uint8_t)((touch_logged + 1u) % 120u);   /* (a multiple of TOUCH_LOG, under 128) */
}
