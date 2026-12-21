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
#define TOUCH_FIRM_LO 400                 /* where a key's firm landing can lie at all (what is kept in the flash counts from here) */
#define TOUCH_FIRM_BAND 80                /* a key learns to land firmer than its setting's start by so much at most */
#define TOUCH_AT_FIRM 857                 /* a press as firm as that is this far up the scale (of 1000): it plays about 119, */
                                          /* and all of it takes a press clearly firmer (0.2 of an octave of the reading more) */
#define TOUCH_LIGHT 896                   /* ... this high as light */
#define TOUCH_FEELS 4u                    /* the TOUCH setting (GLO, SELECT): */
enum { FEEL_LIGHT, FEEL_MEDIUM, FEEL_HEAVY, FEEL_FIXED };
/* a firm press of a key that has not been learnt yet lands at this driven reading (Mika's soft keys: 560 .. 630; pressed
 * hard 450 .. 530); FIXED: every note TOUCH_FIXED, however it is struck */
static const uint16_t TOUCH_FIRM[TOUCH_FEELS] = {620, 560, 500, 560};
/* the top keys: how far a firm press lifts the line above its rest (43 measured; the others by ear, not measured) */
static const uint8_t TOUCH_TOP[TOUCH_FEELS] = {37, 43, 50, 43};
static uint8_t touch_feel = FEEL_MEDIUM;
#define TOUCH_TOP0 20u                    /* the first of them */

static volatile struct {
    uint16_t v, d;                        /* the last plain reading; the lowest driven one since the touch */
    uint16_t now;                         /* the last driven reading (the pressure, while it is held) */
    uint8_t dn, up;                       /* driven readings since the touch; readings running above LIFTED */
    uint8_t down, set;                    /* touched; its strength is settled */
    uint16_t base16, peak;                /* a top key: the line's rest (x 16); how far above it since the press */
} touch[NKEYS];
static volatile uint8_t touch_reads[2];    /* the lower keys (0), the top ones (1): a press has read inside the scale */
/* Each key its own scale (the idea is Frodhes': a key learns its firmest landing). The pills differ, so each lower
 * key keeps where its firm presses land, firm8 (the driven reading x 8), and its scale runs from TOUCH_LIGHT to there.
 * It starts where the TOUCH setting says and learns from the presses themselves, once each (touch_note): one that
 * lands firmer pulls it a quarter of the way there, so it takes a few of them and one stray reading does little.
 * Softer ones change nothing. (Until 1.4.0 they let it up again: a key played softly for a while then played every
 * press from a medium one on at 125 .. 127, issue 1. Learning both ways made it worse for Velo too, and MONK-1
 * ships with it off. How softly somebody plays is for them to say: that is the setting.) And it stays within
 * TOUCH_FIRM_BAND of its start, or after some hard playing all settings would be the same. Another setting: the
 * keys start anew. The app keeps them in the flash (touch_get, touch_set). */
static uint16_t touch_firm8[TOUCH_TOP0];
static uint32_t touch_firm(uint32_t k) { return k < TOUCH_TOP0 && touch_firm8[k] ? touch_firm8[k] / 8u : TOUCH_FIRM[touch_feel]; }   /* (0: not set up yet) */
static void touch_set_feel(uint32_t f)
{
    uint32_t k;
    touch_feel = (uint8_t)(f < TOUCH_FEELS ? f : FEEL_MEDIUM);
    for (k = 0; k < TOUCH_TOP0; k++)
        touch_firm8[k] = (uint16_t)(TOUCH_FIRM[touch_feel] * 8u);
}
#define TOUCH_TOP_READS 10u               /* the top keys: a rise this far is a reading, not the line's noise */

static void touch_init(void)
{
    uint32_t k;
    touch_reads[0] = touch_reads[1] = 0;
    for (k = 0; k < TOUCH_TOP0; k++)
        if (!touch_firm8[k])              /* (what the app has put there from the flash stays) */
            touch_firm8[k] = (uint16_t)(TOUCH_FIRM[touch_feel] * 8u);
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
        touch[k].now = (uint16_t)v;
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
 * always played 100; this puts it around 95. And they end at 36, not at 1: the lightest presses read alike (the
 * pill barely conducts, and keys differ most there), and a note that was played is to be heard */
static uint32_t touch_strength(uint32_t k, int late)
{
    /* 36 + 91 x^0.6, 36 + 91 x^1.5. The lower keys' was x^0.5 up to a reading of 530: played on the FM-1 (104 presses
     * of all keys, soft, medium, hard: sounds/backups/keys-2026-12-19.json) a medium press read 550 .. 650 and came out
     * at 103 .. 122, a hard one 450 .. 530 and always at 127: half of all presses 117 or more, so medium and hard sounded
     * alike. Now a medium press is about 97, a hard one about 115, and 127 is for the hardest (440).
     * (x^0.8 from 24 was tried on the FM-1 the same day: played "normally hard", the low keys came out very quiet. Their
     * presses read 550 .. 620 mostly, but every third one 730 .. 860, a weaker finger of a chord or a key caught early,
     * and those played 34 .. 58, which with SYN_TOUCH is 10 dB down. Here they play 51 .. 76.) */
    static const uint8_t KEYS[33] = {36, 47, 53, 58, 62, 66, 69, 73, 76, 79, 81, 84, 87, 89, 91, 94, 96,
                                     98, 100, 103, 105, 107, 109, 111, 113, 114, 116, 118, 120, 122, 124, 125, 127};
    static const uint8_t TOP[33] = {36, 37, 37, 39, 40, 42, 43, 45, 47, 50, 52, 54, 57, 60, 62, 65, 68,
                                    71, 74, 78, 81, 84, 88, 91, 95, 99, 103, 107, 110, 115, 119, 123, 127};
    /* HEAVY: 36 + 91 x^0.85, more of the scale for soft and medium presses */
    static const uint8_t HEAVY[33] = {36, 41, 45, 48, 52, 55, 58, 61, 64, 67, 70, 73, 76, 78, 81, 84, 86, 89, 92, 94, 97, 100, 102, 105, 107, 110, 112, 115, 117, 120, 122, 125, 127};
    int32_t r, lo, hi;
    if (k >= NKEYS || touch_feel == FEEL_FIXED || !touch_reads[k >= TOUCH_TOP0])
        return TOUCH_FIXED;
    if (k >= TOUCH_TOP0) {
        if (touch[k].dn < 2u && !late)
            return 0;
        if (!touch[k].dn || !touch[k].peak)
            return late ? TOUCH_FIXED : 0;   /* (no reading at all: not "as light as can be") */
        return touch_curve(TOP, (int32_t)(touch[k].peak * 1024u / TOUCH_TOP[touch_feel]));
    }
    if (!touch[k].set && !late)
        return 0;
    if (!touch[k].dn)
        return TOUCH_FIXED;
    r = (int32_t)touch[k].d - TOUCH_BASE;
    hi = touch_lg12((uint32_t)(TOUCH_LIGHT - TOUCH_BASE));
    lo = hi - (hi - touch_lg12(touch_firm(k) - TOUCH_BASE)) * 1000 / TOUCH_AT_FIRM;
    return touch_curve(touch_feel == FEEL_HEAVY ? HEAVY : KEYS, (hi - touch_lg12((uint32_t)(r < 1 ? 1 : r))) * 1024 / (hi - lo));
}

/* The pressure on a held key (0 .. 127), the way MONK-1 and Felucca count it: how far the pill's resistance has
 * fallen below where the key rests, on the logarithm's scale. Not below where it landed: a key goes on settling after
 * the note, so for TOUCH_SETTLE ms the rest follows the reading down at once (MONK-1 and ChoralRoot wait as long;
 * less, and a slow key swells by itself), then only creeps after it, and comes back up at once when the
 * key is eased. A key so lightly touched that it has not settled counts from its first reading. TOUCH_DEAD of an
 * octave is noise; TOUCH_LEAN more is all of it. Smoothed over ~30 ms.
 * The main loop asks every TOUCH_EVERY ms, for a key the contact says is down (held: 0 lets it go). Only the keys
 * of the two lower rows: the top ones are read too coarsely for it. */
#define TOUCH_SETTLE 250u
#ifndef TOUCH_EVERY
#define TOUCH_EVERY 5u
#endif
#define TOUCH_DEAD 164                    /* 0.04 of an octave (Q12) */
#define TOUCH_LEAN 1100                   /* 0.27 of an octave: Felucca's SENS 8 of 10. With 0.46 a firm lean read 40 .. 80 of 127 (same record) */
static struct { int32_t base, s; uint32_t t0; uint8_t down; } lean[TOUCH_TOP0];
static uint32_t touch_pressure(uint32_t k, uint32_t now_ms, int held)
{
    int32_t d16, x, by;
    uint32_t d;
    if (k >= TOUCH_TOP0)
        return 0;
    if (!held || !touch_reads[0] || !touch[k].dn) {
        lean[k].down = 0;
        lean[k].s = 0;
        return 0;
    }
    d = touch[k].now;
    d16 = (int32_t)((d > TOUCH_BASE + 1u ? d - TOUCH_BASE : 1u) << 16);
    if (!lean[k].down) {
        lean[k].down = 1;
        lean[k].base = d16;
        lean[k].t0 = now_ms;
    }
    if (d16 > lean[k].base)
        lean[k].base = d16;               /* eased off: that is the rest now */
    else
        lean[k].base += (d16 - lean[k].base) >> (now_ms - lean[k].t0 < TOUCH_SETTLE ? 2 : 10);
    by = touch_lg12((uint32_t)lean[k].base) - touch_lg12((uint32_t)d16);
    x = (by - TOUCH_DEAD) * 32768 / TOUCH_LEAN;
    x = x < 0 ? 0 : x > 32767 ? 32767 : x;
    lean[k].s += ((x - lean[k].s) * 11) >> 6;
    return (uint32_t)((lean[k].s * 127 + 16384) >> 15);
}

/* a key's firm landing as a byte to keep (two counts a step from TOUCH_FIRM_LO), and from such a byte */
static uint32_t touch_get(uint32_t k)
{
    uint32_t f = touch_firm(k);
    return f < TOUCH_FIRM_LO ? 0u : (f - TOUCH_FIRM_LO) / 2u;
}
static void touch_set(uint32_t k, uint32_t byte)
{
    uint32_t f = TOUCH_FIRM_LO + 2u * byte, hi = TOUCH_FIRM[touch_feel], lo = hi - TOUCH_FIRM_BAND;
    if (k < TOUCH_TOP0)                   /* (within what the setting allows) */
        touch_firm8[k] = (uint16_t)((f < lo ? lo : f > hi ? hi : f) * 8u);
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
    if (k < TOUCH_TOP0 && touch_feel != FEEL_FIXED && touch_reads[0] && touch[k].set) {   /* the key learns from a firmer press */
        uint32_t lo = TOUCH_FIRM[touch_feel] - TOUCH_FIRM_BAND, f8 = touch_firm8[k] ? touch_firm8[k] : TOUCH_FIRM[touch_feel] * 8u;
        uint32_t d8 = (d < lo ? lo : d) * 8u;
        if (d8 < f8)
            touch_firm8[k] = (uint16_t)(f8 - (f8 - d8 + 3u) / 4u);
    }
    e[0] = (uint8_t)k;
    e[1] = (uint8_t)vel;
    e[2] = (uint8_t)((n > 63u ? 63u : n) | (touch[k].set ? 64u : 0u));
    e[3] = (uint8_t)(d >> 7 & 127u);
    e[4] = (uint8_t)(d & 127u);
    e[5] = (uint8_t)(ms > 127u ? 127u : ms);
    touch_logged = (uint8_t)((touch_logged + 1u) % 120u);   /* (a multiple of TOUCH_LOG, under 128) */
}
