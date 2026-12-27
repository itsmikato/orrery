/* SPDX-License-Identifier: GPL-3.0-only */
/* The six effects of the FM-1, in a fixed chain: DIST > FILTER > PHASER > CHORUS > DELAY > REVERB. Each has
 * an on / off switch and three settings (0..100; FILTER's and REVERB's first is a type 0..2). Integer only.
 * DELAY is a tape's: kept at half the rate, every repeat duller and warmer than the last and a little unsteady in pitch,
 * the repeats left and right in turn. REVERB is eight delay lines that feed each other (each gets itself less a quarter
 * of the sum of all eight), behind two allpasses that smear what comes in; two of the lines' lengths drift slowly.
 * In: the voices' mix a part (the keys', then the sequencer's tracks), mono, Q23. Out: left and right.
 *
 * As on a mixing desk: DIST, FILTER and PHASER are a part's own, each part through its own with its own
 * settings. CHORUS, DELAY and REVERB there is one of each (their buffers are large): a part sends as much of
 * itself into them as its own MIX says, none with the effect off; how they are set (rate, time, type ..) is
 * the keys'. With only the keys sounding that is the chain as it always was.
 *
 * And six for ALL, the whole mix, with settings of their own (all_on, all_p): its CHORUS, DELAY and REVERB are sent the
 * sum of the parts and, while they are on, say how the shared ones are set; its DIST, FILTER and PHASER come last, over
 * everything there is to hear, left and right each through its own, faded in and out against the mix as it was.
 *
 * The main loop only writes the settings (single bytes: on, p); the audio works with its own copy (lon, lp), taken once a
 * block (fx_begin). What would jump (an effect on or off, another type or time, another sound's values) is taken while
 * that effect is silent: 6 ms down, the change, 6 ms up again. */
#define FX_PARTS 5u                       /* the keys' part and the tracks' (synth.c: 1 + SYN_TRACKS) */
enum { FX_DIST, FX_FILTER, FX_PHASER, FX_CHORUS, FX_DELAY, FX_REVERB, FX_N,
       FX_PUMP = FX_N, FX_ALL_N };           /* ALL has one more, between the parts: each kick pushes the others down */
#define CH_LEN 2048u
#define DL_LEN 32768u                     /* (at half the rate: 1.48 s, twice the longest TIME) */
#define RV_LINE 2048u                     /* REVERB: room for a line; ROOM, HALL, PLATE: their lengths */
#define RV_N 8u
static const uint16_t RV_LEN[3][RV_N] = {{443, 509, 577, 641, 709, 787, 853, 919}, {1021, 1163, 1327, 1429, 1559, 1699, 1871, 1999},
                                          {733, 811, 907, 997, 1103, 1187, 1283, 1381}};
#define RV_IN0 256u                       /* ... and for the two allpasses in front (142 and 379 samples) */
#define RV_IN1 512u
#define RV_OUT 256                        /* a line's sample into the mix */

typedef struct {                          /* a part's own three effects, as they run */
    struct { int32_t pre, was, out, lp[2]; } d;   /* DIST: what goes in, softened; the sample before, in and out; its tone filter */
    int32_t f_low, f_band;                /* FILTER */
    int32_t ph_z[4], ph_fb;               /* PHASER: its stages, what it feeds back */
    uint32_t ph_lfo;
} fx_own_t;
typedef struct { int32_t g, dir; } fx_ramp_t;   /* 0 shut .. 256 open, and what a sample adds in this block (-1, 0, 1) */
static struct {
    uint8_t on[FX_N], p[FX_N][3];         /* the keys' settings: what the FX page shows and sets */
    uint8_t ton[FX_PARTS - 1u][FX_N], tp[FX_PARTS - 1u][FX_N][3];   /* the tracks' (fx_set_track) */
    fx_own_t own[FX_PARTS];
    uint8_t lon[FX_N], lp[FX_N][3];       /* the keys' settings as the audio has them (fx_begin) */
    fx_ramp_t mine, sh[3];                /* how open the keys' own three are, and CHORUS, DELAY, REVERB */
    uint8_t all_on[FX_ALL_N], all_p[FX_ALL_N][3]; /* ALL's settings (the main loop's), and as the audio has them */
    uint8_t all_lon[FX_ALL_N], all_lp[FX_ALL_N][3];
    fx_own_t all[2];                      /* ... its own three, left and right */
    fx_ramp_t all_in[3], send[2][3];      /* ... how much of each is heard; how open the keys' and ALL's ways into the shared ones are */
    struct {                              /* PUMP */
        uint32_t t;                       /* blocks since the last kick */
        volatile uint32_t kicks;          /* how many there were (the screen) */
        volatile int32_t g1;              /* 4096: open; what the others are down to at the end of this block, */
        int32_t g0;                       /* ... and were at its start */
        uint8_t kit;                      /* bit t: part t is a kit, which is never pushed */
    } pump;
    uint8_t sp[3][2];                     /* CHORUS, DELAY, REVERB: how they are set (their first two values), whoever says so */
    uint8_t tail;                         /* bit e: effect e, switched off, is to ring out as it is set (the main loop says it: SEL) */
    uint32_t calm[3];                     /* ... for so many blocks nothing has gone into it or come out */
    uint8_t run[3];                       /* CHORUS, DELAY, REVERB: some part has it on, or it is still going down */
    uint32_t wipe[3];                     /* ... not running: so many bytes of its lines are empty again */
    int16_t ch_buf[CH_LEN];               /* CHORUS */
    uint32_t ch_w, ch_lfo;
    int16_t dl_buf[DL_LEN];               /* DELAY */
    uint32_t dl_w, dl_lfo, dl_odd;
    int32_t dl_pre, dl_in, dl_lp, dl_hp, dl_was[2], dl_now[2];   /* the sample before; the way back's filters; the two taps, last and now */
    int16_t rv_buf[RV_N][RV_LINE], rv_in0[RV_IN0], rv_in1[RV_IN1];   /* REVERB */
    uint32_t rv_w, rv_lfo[2];
    int32_t rv_lp[RV_N], rv_mod[2];
    uint16_t cut[100];                    /* FILTER: its coefficient per cutoff step (100 Hz .. 20 kHz) */
} fx;

static __attribute__((noinline)) int32_t mq15(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }
/* x times a coefficient c (Q15, within +-65536), the same result to the bit, in two 32-bit multiplies: the 64-bit
 * one has to be a call on this processor (above), and the effects make dozens of them a sample. x: within +-2^29 */
static inline int32_t mq15c(int32_t x, int32_t c) { return (x >> 15) * c + (((x & 32767) * c) >> 15); }
static int32_t sat16(int32_t x) { return x > 32767 ? 32767 : x < -32767 ? -32767 : x; }
static int32_t fx_sin(uint32_t ph)        /* sine of a 32-bit phase, Q15 */
{
    uint32_t i = ph >> 22;
    int32_t a = SINE[i], b = SINE[i + 1u];
    return a + (((b - a) * (int32_t)((ph >> 7) & 0x7FFFu)) >> 15);
}
/* FILTER's cutoff step as Hz: 100 x 200 ^ (step / 99) */
static __attribute__((noinline)) uint32_t fx_cut_hz(uint32_t step)   /* (on its own: its 64-bit multiply away from fx_init's 16-bit loads) */
{
    uint32_t hz_q8 = 100u << 8, i;
    for (i = 0; i < step && i < 99u; i++)
        hz_q8 = (uint32_t)(((uint64_t)hz_q8 * 69139u) >> 16);      /* x 200 ^ (1 / 99) */
    return hz_q8 >> 8;
}

/* every effect's three values as a sound has them that never had its effects touched */
static const uint8_t FX_USUAL[FX_N][3] = {{40, 60, 70}, {0, 70, 20}, {30, 60, 50}, {30, 50, 50}, {40, 40, 35}, {1, 50, 30}};
static const uint8_t FX_ALL[FX_ALL_N][3] = {{40, 60, 70}, {0, 99, 30}, {30, 60, 50}, {30, 50, 50}, {40, 45, 40}, {1, 55, 35}, {60, 40, 0}};   /* ALL's: the filter open, to be turned down */
static void fx_init(void)
{
    uint32_t i;
    memset(&fx, 0, sizeof fx);
    memcpy(fx.p, FX_USUAL, sizeof FX_USUAL);
    memcpy(fx.lp, FX_USUAL, sizeof FX_USUAL);
    memcpy(fx.all_p, FX_ALL, sizeof FX_ALL);
    memcpy(fx.all_lp, FX_ALL, sizeof FX_ALL);
    for (i = 0; i < 3u; i++)
        memcpy(fx.sp[i], FX_USUAL[FX_CHORUS + i], 2);
    fx.mine.g = 256;
    fx.pump.t = 1u << 20;
    fx.pump.g0 = fx.pump.g1 = 4096;
    fx.wipe[0] = sizeof fx.ch_buf;        /* (empty as they are) */
    fx.wipe[1] = sizeof fx.dl_buf;
    fx.wipe[2] = sizeof fx.rv_buf;
    for (i = 0; i < 100u; i++) {          /* a state-variable filter run twice a sample: f = 2 sin(pi fc / 2 fs) */
        int32_t f = 2 * fx_sin(fx_cut_hz(i) * 24348u);        /* (2^32 / (4 x 44100): 20 kHz stays in 32 bits) */
        fx.cut[i] = (uint16_t)(f > 26000 ? 26000 : f);   /* (0.8: about 11 kHz, where it is still well-behaved) */
    }
}

/* what goes round again, g of x: rounded towards nothing. (Rounded down, as mq15c does, what is left of a tail comes
 * to rest a little below 0 and never goes away.) */
static int32_t fx_again(int32_t x, int32_t g) { return mq15c(x, g) + (x < 0); }

/* a tape's curve: the louder, the rounder, no corner anywhere */
static const int16_t FX_TANH[98] = {0, 2045, 4075, 6073, 8025, 9919, 11742, 13486, 15142, 16706, 18173, 19541, 20812, 21986, 23065, 24053, 24955, 25775, 26518, 27190, 27796, 28340, 28829, 29267, 29659, 30009, 30321, 30599, 30846, 31066, 31261, 31435, 31588, 31725, 31845, 31952, 32047, 32131, 32205, 32270, 32328, 32380, 32425, 32465, 32500, 32531, 32559, 32583, 32605, 32624, 32641, 32656, 32669, 32680, 32690, 32699, 32707, 32714, 32720, 32726, 32731, 32735, 32739, 32742, 32745, 32748, 32750, 32752, 32754, 32755, 32757, 32758, 32759, 32760, 32761, 32761, 32762, 32763, 32763, 32764, 32764, 32764, 32765, 32765, 32765, 32765, 32766, 32766, 32766, 32766, 32766, 32766, 32766, 32766, 32766, 32767, 32767, 32767};   /* tanh(i / 16), Q15 */
/* x (Q23) along it: next to nothing happens to a note, a loud chord is held together a little */
static int32_t fx_warm(int32_t x)
{
    int32_t a = x < 0 ? -x : x, i, y;
    a = a > (96 << 19) ? 96 << 19 : a;
    i = a >> 19;
    y = FX_TANH[i] * 256 + ((FX_TANH[i + 1] - FX_TANH[i]) * ((a >> 4) & 32767) >> 7);
    return x < 0 ? -y : y;
}
/* a filter's state a share g of the way to x, and all the way in the end (a step is never nothing) */
static int32_t fx_toward(int32_t st, int32_t x, int32_t g)
{
    int32_t d = x - st, inc = mq15c(d, g);
    return st + (d > 0 && !inc ? 1 : inc);
}
/* what a line of n samples (n a power of two) held d samples ago, d in 1/256 */
static int32_t fx_tap(const int16_t *buf, uint32_t n, uint32_t w, uint32_t d)
{
    int32_t a = buf[(w - (d >> 8)) & (n - 1u)], b = buf[(w - (d >> 8) - 1u) & (n - 1u)];
    return a + (((b - a) * (int32_t)(d & 255u)) >> 8);
}
static int32_t fx_allpass(int16_t *buf, uint32_t n, uint32_t w, uint32_t len, int32_t in)
{
    int32_t b = buf[(w - len) & (n - 1u)], y = b - in;
    buf[w & (n - 1u)] = (int16_t)sat16(in + b / 2);
    return y;
}

/* how far a value may move at once without a fade, per effect (DELAY's time and the types: not at all) */
static const uint8_t FX_NEAR[FX_N][3] = {{8, 8, 8}, {0, 8, 8}, {255, 8, 8}, {255, 1, 8}, {0, 8, 8}, {0, 8, 8}};
static uint32_t fx_off(uint32_t e, const uint8_t *p, const uint8_t *lp, uint32_t n)   /* the first n values: one of them has moved further than that */
{
    uint32_t i, far = 0;
    for (i = 0; i < n; i++)
        far |= (uint32_t)((p[i] > lp[i] ? p[i] - lp[i] : lp[i] - p[i]) > FX_NEAR[e][i]);
    return far;
}
static uint32_t fx_far(uint32_t e)        /* the keys' own three */
{
    return (fx.on[e] & 1u) != fx.lon[e] || (fx.lon[e] && fx_off(e, fx.p[e], fx.lp[e], 3u));
}
/* a filter's cutoff on its way: a step a block (99 in 0.14 s), so that a knob turned fast is a sweep and no staircase */
static void fx_glide(uint8_t *lp, const uint8_t *p)
{
    uint8_t cut = (uint8_t)(lp[1] < p[1] ? lp[1] + 1u : lp[1] > p[1] ? lp[1] - 1u : lp[1]);
    memcpy(lp, p, 3);
    lp[1] = cut;
}
static void fx_take(uint32_t e)
{
    fx.lon[e] = fx.on[e] & 1u;
    memcpy(fx.lp[e], fx.p[e], sizeof fx.lp[e]);
}
/* empty up to 4 KiB more of what a shared effect remembers: what rang in it once is not to come back with it */
static void fx_wipe(uint32_t c)
{
    uint8_t *b = c == 0 ? (uint8_t *)fx.ch_buf : c == 1 ? (uint8_t *)fx.dl_buf : (uint8_t *)fx.rv_buf;
    uint32_t all = c == 0 ? sizeof fx.ch_buf : c == 1 ? sizeof fx.dl_buf : sizeof fx.rv_buf, n = all - fx.wipe[c];
    if (!n)
        return;
    n = n > 4096u ? 4096u : n;
    if (!fx.wipe[c] && c == 1)
        fx.dl_pre = fx.dl_in = fx.dl_lp = fx.dl_hp = fx.dl_was[0] = fx.dl_was[1] = fx.dl_now[0] = fx.dl_now[1] = 0;
    if (!fx.wipe[c] && c == 2) {
        memset(fx.rv_in0, 0, sizeof fx.rv_in0);
        memset(fx.rv_in1, 0, sizeof fx.rv_in1);
        memset(fx.rv_lp, 0, sizeof fx.rv_lp);
    }
    memset(b + fx.wipe[c], 0, n);
    fx.wipe[c] += n;
}
/* PUMP: TIME in blocks, 60 to 660 ms, and how far down the others are (256: all of DEPTH) t blocks after a kick: they stay
 * there a little and come back without an edge */
static uint32_t fx_pump_len(uint32_t time) { return (60u + 6u * (time > 100u ? 100u : time)) * (AUDIO_FS / 100u) / (AUDIO_BLOCK * 10u); }
static int32_t fx_pump_down(uint32_t t, uint32_t time)
{
    uint32_t len = fx_pump_len(time), s = t < len ? 256u - t * 256u / len : 0u;
    return (int32_t)(s * s * (768u - 2u * s) >> 16);
}
/* the audio: a kit's kick starts */
static void fx_kick(void)
{
    fx.pump.t = 0;
    fx.pump.kicks++;
}
static void fx_pump_block(void)           /* ... and a block of it: 6 ms from open to shut at the quickest, no click */
{
    const uint8_t *p = fx.all_p[FX_PUMP];
    int32_t depth = fx.all_on[FX_PUMP] & 1u ? (p[0] > 100u ? 100 : p[0]) * 4096 / 100 : 0;
    int32_t want = 4096 - depth * fx_pump_down(fx.pump.t, p[1]) / 256, g = fx.pump.g1;
    fx.pump.g0 = g;
    fx.pump.g1 = want < g - 1024 ? g - 1024 : want > g + 1024 ? g + 1024 : want;
    if (fx.pump.t < 1u << 20)
        fx.pump.t++;
}
/* sample i of a block of what is pushed */
static inline int32_t fx_push(int32_t x, uint32_t i)
{
    int32_t g = fx.pump.g0 + (fx.pump.g1 - fx.pump.g0) * (int32_t)(i + 1u) / (int32_t)FM6_N;
    return (x >> 12) * g + (((x & 4095) * g) >> 12);
}
static int fx_pushed(void) { return (fx.pump.g0 & fx.pump.g1) != 4096; }
/* the audio, before a block's first part: the settings as they are now, or the way to them */
#define FX_TAIL 1100u                     /* blocks (1.6 s: longer than the longest TIME and its second tap) without a sound: it has rung out */
static void fx_begin(void)
{
    uint32_t e, c, t, k, far = 0;
    fx_pump_block();
    for (e = 0; e < FX_CHORUS; e++)
        far |= fx_far(e);
    if (far && fx.mine.g > 0) {
        fx.mine.dir = -1;
    } else {
        if (far) {
            uint32_t ph = fx.own[0].ph_lfo;
            memset(&fx.own[0], 0, sizeof fx.own[0]);
            fx.own[0].ph_lfo = ph;
        }
        if (!far && fx.lon[FX_FILTER])
            fx_glide(fx.lp[FX_FILTER], fx.p[FX_FILTER]);
        else
            fx_take(FX_FILTER);
        fx_take(FX_DIST);
        fx_take(FX_PHASER);
        fx.mine.dir = fx.mine.g < 256;
    }
    for (e = 0; e < FX_CHORUS; e++) {     /* ALL's own three: each back to the mix as it was, the change there, and in again */
        fx_ramp_t *r = &fx.all_in[e];
        uint32_t on = fx.all_on[e] & 1u;
        if (fx.all_lon[e] && (!on || fx_off(e, fx.all_p[e], fx.all_lp[e], 3u)) && r->g > 0) {
            r->dir = -1;
            continue;
        }
        if (!r->g) {                      /* (from silence, but for the phaser's place) */
            for (k = 0; k < 2u; k++)
                if (e == FX_DIST)
                    memset(&fx.all[k].d, 0, sizeof fx.all[k].d);
                else if (e == FX_FILTER)
                    fx.all[k].f_low = fx.all[k].f_band = 0;
                else
                    fx.all[k].ph_fb = 0, memset(fx.all[k].ph_z, 0, sizeof fx.all[k].ph_z);
        }
        if (e == FX_FILTER && r->g > 0)
            fx_glide(fx.all_lp[e], fx.all_p[e]);
        else
            memcpy(fx.all_lp[e], fx.all_p[e], 3);
        fx.all_lon[e] = (uint8_t)on;
        r->dir = on && r->g < 256;
    }
    for (c = 0; c < 3u; c++) {
        uint32_t want, some, ring;
        const uint8_t *how;               /* its settings: ALL's while that is on, else the keys'; switched off by SEL: as it was, for what rings in it */
        e = FX_CHORUS + c;
        some = fx.on[e] & 1u;
        for (t = 0; t < FX_PARTS - 1u; t++)
            some |= fx.ton[t][e];
        want = some | (fx.all_on[e] & 1u);
        ring = !want && fx.run[c] && ((fx.tail >> e) & 1u) && fx.calm[c] < FX_TAIL;
        how = fx.all_on[e] & 1u ? fx.all_p[e] : ((fx.tail >> e) & 1u) && !(fx.on[e] & 1u) ? fx.sp[c] : fx.p[e];
        far = !(want | ring) || fx_off(e, how, fx.sp[c], 2u);
        for (k = 0; k < 2u; k++) {        /* (a MIX that jumps, while it is on) */
            const uint8_t *on = k ? fx.all_on : fx.on, *lon = k ? fx.all_lon : fx.lon;
            const uint8_t *p = k ? fx.all_p[e] : fx.p[e], *lp = k ? fx.all_lp[e] : fx.lp[e];
            far |= (uint32_t)((on[e] & 1u) && lon[e] && (p[2] > lp[2] ? p[2] - lp[2] : lp[2] - p[2]) > FX_NEAR[e][2]);
        }
        if (fx.run[c] && far && fx.sh[c].g > 0) {
            fx.sh[c].dir = -1;
            continue;
        }
        memcpy(fx.sp[c], how, 2);
        for (k = 0; k < 2u; k++) {        /* the two ways in: switched while the effect runs they open and shut by themselves, and what is in it rings on */
            fx_ramp_t *r = &fx.send[k][c];
            uint32_t on = (k ? fx.all_on[e] : fx.on[e]) & 1u;
            uint8_t *lon = k ? &fx.all_lon[e] : &fx.lon[e];
            if (!fx.run[c] || !fx.sh[c].g)
                r->g = on ? 256 : 0;
            r->dir = on ? r->g < 256 : -(r->g > 0);
            *lon = on || r->g > 0;
            if (on)
                memcpy(k ? fx.all_lp[e] : fx.lp[e], k ? fx.all_p[e] : fx.p[e], 3);
        }
        want |= ring;
        if (fx.run[c] && !want)
            fx.run[c] = 0, fx.wipe[c] = 0;
        if (!fx.run[c]) {
            fx_wipe(c);
            fx.sh[c].g = fx.sh[c].dir = 0;
            fx.calm[c] = 0;
            if (!want || fx.wipe[c] < (c == 0 ? sizeof fx.ch_buf : c == 1 ? sizeof fx.dl_buf : sizeof fx.rv_buf))
                continue;
            fx.run[c] = 1;
        }
        fx.sh[c].dir = fx.sh[c].g < 256;
    }
}
/* x as far as a ramp is open, sample i of the block */
static inline int32_t fx_open(int32_t x, const fx_ramp_t *r, uint32_t i)
{
    return r->g == 256 && !r->dir ? x : (x >> 8) * (r->g + r->dir * (int32_t)(i + 1u)) + (((x & 255) * (r->g + r->dir * (int32_t)(i + 1u))) >> 8);
}

/* the main loop: a track's settings (part 1..): the effects on (bit f) and their values, as its sound has them */
static void fx_set_track(uint32_t part, uint32_t on, const uint8_t (*p)[3])
{
    uint32_t e;
    if (part < 1u || part >= FX_PARTS)
        return;
    for (e = 0; e < FX_N; e++)
        fx.ton[part - 1u][e] = (uint8_t)((on >> e) & 1u);
    memcpy(fx.tp[part - 1u], p, sizeof fx.tp[0]);
}

/* A block of the parts' sound on its way to the shared effects: what stays dry, and what each shared effect is
 * sent. Two of them when two cores share the parts: each core adds into its own, and they are added up after */
typedef struct { int32_t dry[FM6_N], ch[FM6_N], dl[FM6_N], rv[FM6_N]; } fx_sum_t;

/* PHASER: its stages' coefficient (Q15) with the turning point at 200 x 30 ^ (i / 32) Hz */
static const int16_t PH_A[33] = {31847, 31746, 31633, 31508, 31370, 31217, 31047, 30860, 30653, 30424, 30171, 29892, 29585, 29246, 28874, 28464, 28015, 27522, 26983, 26393, 25749, 25047, 24282, 23452, 22551, 21576, 20521, 19383, 18157, 16838, 15419, 13895, 12258};

/* DIST: a tape driven too hard. The louder, the rounder (tanh, no corner anywhere), and dull at both ends of it: the top is
 * taken off before, so that what is hardly there is not made harsh, and TONE is two low-passes after it. The curve runs at
 * twice the rate, with a point between two samples: the overtones a high note gets there fold back far less */
/* at GAIN 0, 10 .. 100: into the curve (Q8; twice as much every 20), and out of it again, so that GAIN turns the sound and
 * not so much the loudness (Q8) */
static const uint16_t FX_DRIVE[11] = {256, 512, 724, 1024, 1448, 2048, 2896, 4096, 5793, 8192, 11585};
static const uint16_t FX_MAKE[11] = {387, 640, 583, 475, 390, 353, 328, 307, 291, 281, 275};
static inline int32_t fx_tanh(int32_t v)  /* Q12 -> Q15 */
{
    int32_t a = v < 0 ? -v : v, y;
    a = a > 24575 ? 24575 : a;
    y = FX_TANH[a >> 8] + (((FX_TANH[(a >> 8) + 1] - FX_TANH[a >> 8]) * (a & 255)) >> 8);
    return v < 0 ? -y : y;
}
static void fx_tape(fx_own_t *o, const uint8_t *p, int32_t *io, uint32_t n)
{
    uint32_t g = p[0] > 99u ? 99u : p[0], q = g / 10u, f = g % 10u, i;
    int32_t drive = (int32_t)(FX_DRIVE[q] * (10u - f) + FX_DRIVE[q + 1u] * f) / 10;
    int32_t make = (int32_t)(FX_MAKE[q] * (10u - f) + FX_MAKE[q + 1u] * f) / 10, tone = 2500 + p[1] * 290;
    for (i = 0; i < n; i++) {
        int32_t v, y, mid;
        o->d.pre += mq15c(io[i] - o->d.pre, 14000);
        v = o->d.pre > (1 << 24) ? 1 << 24 : o->d.pre < -(1 << 24) ? -(1 << 24) : o->d.pre;
        v = (mq15c(v, drive) + 2) >> 2;   /* (a single note is about a quarter, 1024, at GAIN 0; rounded only now: silence stays silent) */
        mid = fx_tanh((o->d.was + v) / 2);
        o->d.was = v;
        y = fx_tanh(v);
        v = (o->d.out + 2 * mid + y) / 4; /* (back to the rate: the two and the one before, the middle one double) */
        o->d.out = y;
        o->d.lp[0] += mq15c((v * make >> 2) - o->d.lp[0], tone);
        o->d.lp[1] += mq15c(o->d.lp[0] - o->d.lp[1], tone);
        io[i] = o->d.lp[1] / 100 * p[2];
    }
}
/* n samples (mono, Q23) through distortion, filter and phaser, those that are on, with the state o: in place */
static void fx_three(fx_own_t *o, const uint8_t *on, const uint8_t (*set)[3], int32_t *io, uint32_t n)
{
    const uint8_t *p;
    uint32_t i, k;
    if (!(on[FX_DIST] | on[FX_FILTER] | on[FX_PHASER]))
        return;
    if (on[FX_DIST])
        fx_tape(o, set[FX_DIST], io, n);
    if (!(on[FX_FILTER] | on[FX_PHASER]))
        return;
    for (i = 0; i < n; i++) {
        int32_t x = io[i];
        if (on[FX_FILTER]) {          /* low, band or high pass with resonance */
            int32_t fc, q, high = 0;
            p = set[FX_FILTER];
            fc = fx.cut[p[1] > 99 ? 99 : p[1]];
            q = 1311 + (100 - p[2]) * (100 - p[2]) * 642 / 100;   /* damping: 2 (none) .. 0.04, heard evenly over the knob */
            if (q > 62000 - fc)       /* this filter only stays stable while damping < 2 - f: at a high cutoff */
                q = 62000 - fc;       /* it gets less (a little resonance comes with it) */
            for (k = 0; k < 2u; k++) {
                int32_t b = o->f_band >> 13, d = q + (b * b >> 4);   /* (the louder it rings the more it is held: it sings, and does not shriek) */
                o->f_low += mq15c(o->f_band, fc);
                high = x - o->f_low - mq15c(o->f_band, d > 62000 - fc ? 62000 - fc : d);
                o->f_band += mq15c(high, fc);
                o->f_band = o->f_band > (1 << 27) ? 1 << 27 : o->f_band < -(1 << 27) ? -(1 << 27) : o->f_band;
                o->f_low = o->f_low > (1 << 27) ? 1 << 27 : o->f_low < -(1 << 27) ? -(1 << 27) : o->f_low;
            }
            x = p[0] == 0 ? o->f_low : p[0] == 1 ? o->f_band : high;
            x = fx_warm(x);
        }
        if (on[FX_PHASER]) {          /* four all-pass stages swept by a triangle, fed back into themselves and */
            int32_t tri, a, y;        /* mixed with the dry sound: two notches travelling up and down */
            uint32_t at;
            p = set[FX_PHASER];
            o->ph_lfo += (5u + p[0] * 5u) * 974u;               /* 0.05 .. 5 Hz */
            tri = (int32_t)(o->ph_lfo >> 16);
            tri = tri < 32768 ? tri : 65535 - tri;
            /* the stages' turning point: from 200 Hz up to, at full DEPTH, 6 kHz, evenly in pitch (an octave takes as
             * long low down as high up: as long among the notes as above them); the first notch lies at 0.4 of the
             * turning point, the second at 2.4 */
            at = (uint32_t)tri * (p[1] > 100u ? 100u : p[1]) / 100u;   /* 0 .. 32767: 32 steps of 1024 */
            a = PH_A[at >> 10] + (((PH_A[(at >> 10) + 1u] - PH_A[at >> 10]) * (int32_t)(at & 1023u)) >> 10);
            y = x + o->ph_fb / 2;     /* (feedback 0.5: the notches' edges sharper) */
            y = y > (1 << 26) ? 1 << 26 : y < -(1 << 26) ? -(1 << 26) : y;
            for (k = 0; k < 4u; k++) {
                int32_t z = o->ph_z[k] - mq15c(y, a);
                o->ph_z[k] = y + mq15c(z, a);
                y = z;
            }
            o->ph_fb = y;
            k = p[2] * 192u / 100u;   /* the share of the swept sound: half (the deepest notches) from MIX 67 on */
            x += (y - x) / 256 * (int32_t)(k > 128u ? 128u : k);
        }
        io[i] = x;
    }
}

/* part t's n samples (in[]) through its own effects (its own state and settings, nobody else's), added into s. A part
 * is one core's for the block: this touches nothing shared */
static void fx_own(uint32_t t, const int32_t *in, uint32_t n, fx_sum_t *s)
{
    const uint8_t *on = t ? fx.ton[t - 1u] : fx.lon;
    const uint8_t (*set)[3] = t ? fx.tp[t - 1u] : fx.lp;
    int32_t io[FM6_N], *to[3] = {s->ch, s->dl, s->rv};
    uint32_t i, c, push = fx_pushed() && !((fx.pump.kit >> t) & 1u);
    memcpy(io, in, n * sizeof *io);
    fx_three(&fx.own[t], on, set, io, n);
    for (i = 0; i < n; i++) {
        io[i] = t ? io[i] : fx_open(io[i], &fx.mine, i);
        s->dry[i] += push ? fx_push(io[i], i) : io[i];
    }
    for (c = 0; c < 3u; c++)              /* and as much of it into each shared effect as its own MIX says */
        if (on[FX_CHORUS + c])
            for (i = 0; i < n; i++) {
                int32_t x = io[i] / 100 * set[FX_CHORUS + c][2];
                to[c][i] += t ? x : fx_open(x, &fx.send[0][c], i);
            }
}
/* the keys' and ALL's share of a shared effect's sound in the next one, as in a chain: chorus into delay, both into reverb */
static int32_t fx_on_into(int32_t wet, uint32_t c, uint32_t i)
{
    uint32_t e = FX_CHORUS + c;
    int32_t x = fx.lon[e] ? fx_open(wet / 100 * fx.lp[e][2], &fx.send[0][c], i) : 0;
    return fx.all_lon[e] ? x + fx_open(wet / 100 * fx.all_lp[e][2], &fx.send[1][c], i) : x;
}

/* ... and the sum of all parts through the shared effects (chorus, delay, reverb) into l[] and r[] */
static void fx_shared(const fx_sum_t *s, int32_t *l, int32_t *r, uint32_t n)
{
    const uint8_t *p;
    const uint32_t run_ch = fx.run[0], run_dl = fx.run[1], run_rv = fx.run[2];   /* (while any part has it on, sounding or not) */
    const int push = fx_pushed();
    int32_t most[3] = {0, 0, 0};
    uint32_t i, k;
    for (i = 0; i < n; i++) {
        int32_t dry = s->dry[i], to_ch = s->ch[i], to_dl = s->dl[i], to_rv = s->rv[i], xl, xr, wet_ch = 0, wet_dl = 0;
        xl = xr = dry;
        if (fx.all_lon[FX_CHORUS])        /* ALL: the sum of the parts, as much as its MIX says */
            to_ch += fx_open(dry / 100 * fx.all_lp[FX_CHORUS][2], &fx.send[1][0], i);
        if (fx.all_lon[FX_DELAY])
            to_dl += fx_open(dry / 100 * fx.all_lp[FX_DELAY][2], &fx.send[1][1], i);
        if (fx.all_lon[FX_REVERB])
            to_rv += fx_open(dry / 100 * fx.all_lp[FX_REVERB][2], &fx.send[1][2], i);
        if (run_ch) {                     /* a short delay swept by a sine, a quarter turn apart left and right */
            int32_t tap[2];
            p = fx.sp[0];
            to_ch = fx_open(to_ch, &fx.sh[0], i);
            fx.ch_buf[fx.ch_w & (CH_LEN - 1u)] = (int16_t)sat16(to_ch >> 8);
            fx.ch_lfo += (10u + p[0] * 8u) * 974u;                  /* 0.1 .. 8 Hz */
            for (k = 0; k < 2u; k++) {
                int32_t d = (529 << 8) + ((fx_sin(fx.ch_lfo + k * 0x40000000u) * (p[1] * 679)) >> 15);   /* 12 ms +- 6 */
                uint32_t at = fx.ch_w - (uint32_t)(d >> 8);
                int32_t a = fx.ch_buf[at & (CH_LEN - 1u)], b = fx.ch_buf[(at - 1u) & (CH_LEN - 1u)];
                tap[k] = fx_open((a << 8) + (b - a) * (d & 255), &fx.sh[0], i);
            }
            fx.ch_w++;
            xl += tap[0] / 128 * 100;     /* (what went in was already the parts' shares) */
            xr += tap[1] / 128 * 100;
            wet_ch = (tap[0] + tap[1]) / 256 * 100;
        }
        if (run_dl) {                     /* 30 .. 740 ms, repeating; the keys' chorus goes into the keys' delay, as in a chain */
            int32_t in, k2;
            p = fx.sp[1];
            in = sat16((fx_open(to_dl, &fx.sh[1], i) + (run_ch ? fx_on_into(wet_ch, 1, i) : 0)) >> 8);
            most[1] |= in < 0 ? -in : in;
            in = fx.dl_pre = fx_toward(fx.dl_pre, in, 16000);     /* (onto the tape: nothing above what half the rate holds) */
            if (fx.dl_odd ^= 1u) {        /* every other sample: the tape moves on a place */
                int32_t g = p[1] * 295, back;
                uint32_t d = (1300u + (p[0] > 100u ? 100u : p[0]) * 314u) * 128u, wow;   /* TIME in places, 1/256 (twice it stays on the tape) */
                fx.dl_lfo += 58436u * 2u;                         /* (0.6 Hz: the pitch 3 cents up and down, the second tap 6) */
                wow = (uint32_t)(2560 + fx_sin(fx.dl_lfo) * 2560 / 32768);
                fx.dl_was[0] = fx.dl_now[0];
                fx.dl_was[1] = fx.dl_now[1];
                fx.dl_now[0] = fx_open(fx_tap(fx.dl_buf, DL_LEN, fx.dl_w, d + wow), &fx.sh[1], i);               /* the first repeat: left */
                back = fx_open(fx_tap(fx.dl_buf, DL_LEN, fx.dl_w, 2u * (d + wow)), &fx.sh[1], i);
                fx.dl_now[1] = fx_again(back, g);                                         /* the second, softer: right */
                fx.dl_lp = fx_toward(fx.dl_lp, back, 18000);      /* what goes round: less treble (2.8 kHz), no rumble (120 Hz) */
                fx.dl_hp = fx_toward(fx.dl_hp, fx.dl_lp, 1100);
                fx.dl_buf[fx.dl_w++ & (DL_LEN - 1u)] = (int16_t)(fx_warm(((fx.dl_in + in) / 2 + fx_again(fx.dl_lp - fx.dl_hp, mq15c(g, g))) * 1024) / 1024);   /* (a tape, too: rounder and warmer with every time round) */
                k2 = 0;
            } else {
                k2 = 1;
            }
            fx.dl_in = in;
            {                             /* (between two places: half way) */
                int32_t a = k2 ? fx.dl_now[0] : (fx.dl_was[0] + fx.dl_now[0]) / 2, b = k2 ? fx.dl_now[1] : (fx.dl_was[1] + fx.dl_now[1]) / 2;
                wet_dl = (a + b) << 7;
                most[1] |= (a < 0 ? -a : a) | (b < 0 ? -b : b);
                xl += (a << 8) + (b << 6);
                xr += (b << 8) + (a << 6);
            }
        }
        if (run_rv) {                     /* ROOM, HALL, PLATE: how large, how long it rings and how dull it gets */
            static const int16_t FB0[3] = {26900, 24900, 25700}, FBR[3] = {40, 67, 57}, DAMP[3] = {13100, 9800, 3300};
            int32_t m, fb, y[RV_N], v[RV_N], sum = 0;
            uint32_t ty, w = fx.rv_w++;
            const uint16_t *len;
            p = fx.sp[2];
            ty = p[0] > 2 ? 2 : p[0];
            len = RV_LEN[ty];
            /* (a quarter of the level into it; the keys' chorus and delay go into the keys' reverb) */
            m = fx_open(to_rv + (run_ch | run_dl ? fx_on_into(wet_ch + wet_dl, 2, i) : 0), &fx.sh[2], i) >> 10;
            most[2] |= m < 0 ? -m : m;
            m = fx_allpass(fx.rv_in0, RV_IN0, w, 142, m);
            m = fx_allpass(fx.rv_in1, RV_IN1, w, 379, m);
            fb = FB0[ty] + (p[1] > 100u ? 100u : p[1]) * FBR[ty];   /* (another TYPE: what rings goes on in the new room) */
            if (!(w & 15u)) {             /* the first and the last line: up to 8 samples longer, slowly to and fro */
                fx.rv_lfo[0] += 484000u;  /* (0.31 and 0.47 Hz) */
                fx.rv_lfo[1] += 734000u;
                fx.rv_mod[0] = 2048 + fx_sin(fx.rv_lfo[0]) / 16;
                fx.rv_mod[1] = 2048 + fx_sin(fx.rv_lfo[1]) / 16;
            }
            y[0] = fx_tap(fx.rv_buf[0], RV_LINE, w, ((uint32_t)len[0] << 8) + (uint32_t)fx.rv_mod[0]);
            for (k = 1; k < RV_N - 1u; k++)
                y[k] = fx.rv_buf[k][(w - len[k]) & (RV_LINE - 1u)];
            y[k] = fx_tap(fx.rv_buf[k], RV_LINE, w, ((uint32_t)len[k] << 8) + (uint32_t)fx.rv_mod[1]);
            if (fx.sh[2].g != 256 || fx.sh[2].dir)   /* (what goes round, too: no edge stays in it) */
                for (k = 0; k < RV_N; k++)
                    y[k] = fx_open(y[k], &fx.sh[2], i);
            for (k = 0; k < RV_N; k++) {
                fx.rv_lp[k] = y[k] + fx_again(fx.rv_lp[k] - y[k], DAMP[ty]);
                v[k] = fx_again(fx.rv_lp[k], fb);
                sum += v[k];
            }
            sum /= 4;
            most[2] |= (y[0] < 0 ? -y[0] : y[0]) | (y[7] < 0 ? -y[7] : y[7]);
            for (k = 0; k < RV_N; k++)
                fx.rv_buf[k][w & (RV_LINE - 1u)] = (int16_t)sat16(m + v[k] - sum);
            xl += (y[0] - y[2] + y[4] - y[6]) * RV_OUT;   /* (lines of their own each side: left and right differ) */
            xr += (y[1] - y[3] + y[5] - y[7]) * RV_OUT;
        }
        if (push) {                       /* PUMP: what chorus, delay and reverb give goes down with the rest */
            xl = dry + fx_push(xl - dry, i);
            xr = dry + fx_push(xr - dry, i);
        }
        l[i] = xl;
        r[i] = xr;
    }
    for (k = 0; k < 3u; k++)              /* ALL's distortion, filter, phaser: over all of it, one after the other */
        if (fx.all_lon[k] && (fx.all_in[k].g || fx.all_in[k].dir)) {
            uint8_t only[FX_CHORUS] = {0, 0, 0};
            uint32_t side;
            only[k] = 1;
            for (side = 0; side < 2u; side++) {
                int32_t wet[FM6_N], *x = side ? r : l;
                memcpy(wet, x, n * sizeof *wet);
                fx_three(&fx.all[side], only, fx.all_lp, wet, n);
                for (i = 0; i < n; i++)
                    x[i] += fx_open(wet[i] - x[i], &fx.all_in[k], i);
            }
        }
    fx.mine.g += fx.mine.dir * (int32_t)n;
    for (k = 0; k < 3u; k++) {
        fx.sh[k].g += fx.sh[k].dir * (int32_t)n;
        fx.all_in[k].g += fx.all_in[k].dir * (int32_t)n;
        fx.send[0][k].g += fx.send[0][k].dir * (int32_t)n;
        fx.send[1][k].g += fx.send[1][k].dir * (int32_t)n;
        fx.calm[k] = most[k] > 3 ? 0u : fx.calm[k] + (fx.calm[k] < FX_TAIL);   /* (3 of 32767: -80 dB) */
    }
}
