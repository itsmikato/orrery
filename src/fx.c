/* SPDX-License-Identifier: GPL-3.0-only */
/* The six effects of the FM-1, in a fixed chain: DIST > FILTER > PHASER > CHORUS > DELAY > REVERB. Each has
 * an on / off switch and three settings (0..100; FILTER's and REVERB's first is a type 0..2). Integer only.
 * DELAY is a tape's: kept at half the rate, every repeat duller than the last and a little unsteady in pitch, the
 * repeats left and right in turn. REVERB is eight delay lines that feed each other (each gets itself less a quarter
 * of the sum of all eight), behind two allpasses that smear what comes in; two of the lines' lengths drift slowly.
 * In: the voices' mix a part (the keys', then the sequencer's tracks), mono, Q23. Out: left and right.
 *
 * As on a mixing desk: DIST, FILTER and PHASER are a part's own, each part through its own with its own
 * settings. CHORUS, DELAY and REVERB there is one of each (their buffers are large): a part sends as much of
 * itself into them as its own MIX says, none with the effect off; how they are set (rate, time, type ..) is
 * the keys'. With only the keys sounding that is the chain as it always was.
 *
 * The main loop only writes the settings (single bytes: on, p); the audio works with its own copy (lon, lp), taken once a
 * block (fx_begin). What would jump (an effect on or off, another type or time, another sound's values) is taken while
 * that effect is silent: 6 ms down, the change, 6 ms up again. */
#define FX_PARTS 5u                       /* the keys' part and the tracks' (synth.c: 1 + SYN_TRACKS) */
enum { FX_DIST, FX_FILTER, FX_PHASER, FX_CHORUS, FX_DELAY, FX_REVERB, FX_N };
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
    int32_t d_lp;                         /* DIST: its tone filter */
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
static void fx_init(void)
{
    uint32_t i;
    memset(&fx, 0, sizeof fx);
    memcpy(fx.p, FX_USUAL, sizeof FX_USUAL);
    memcpy(fx.lp, FX_USUAL, sizeof FX_USUAL);
    fx.mine.g = 256;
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
static int fx_far(uint32_t e, uint32_t running)
{
    uint32_t i;
    if ((fx.on[e] & 1u) != fx.lon[e])
        return 1;
    for (i = 0; running && i < 3u; i++) {
        int32_t d = (int32_t)fx.p[e][i] - (int32_t)fx.lp[e][i];
        if ((d < 0 ? -d : d) > (int32_t)FX_NEAR[e][i])
            return 1;
    }
    return 0;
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
/* the audio, before a block's first part: the settings as they are now, or the way to them */
static void fx_begin(void)
{
    uint32_t e, c, t, far = 0;
    for (e = 0; e < FX_CHORUS; e++)
        far |= (uint32_t)fx_far(e, fx.lon[e]);
    if (far && fx.mine.g > 0) {
        fx.mine.dir = -1;
    } else {
        if (far) {
            uint32_t ph = fx.own[0].ph_lfo;
            memset(&fx.own[0], 0, sizeof fx.own[0]);
            fx.own[0].ph_lfo = ph;
        }
        for (e = 0; e < FX_CHORUS; e++)
            fx_take(e);
        fx.mine.dir = fx.mine.g < 256;
    }
    for (c = 0; c < 3u; c++) {
        uint32_t want;
        e = FX_CHORUS + c;
        want = fx.on[e] & 1u;
        for (t = 0; t < FX_PARTS - 1u; t++)
            want |= fx.ton[t][e];
        if (fx.run[c] && (!want || fx_far(e, 1)) && fx.sh[c].g > 0) {
            fx.sh[c].dir = -1;
            continue;
        }
        fx_take(e);
        if (fx.run[c] && !want)
            fx.run[c] = 0, fx.wipe[c] = 0;
        if (!fx.run[c]) {
            fx_wipe(c);
            fx.sh[c].g = fx.sh[c].dir = 0;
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

/* part t's n samples (in[], mono, Q23) through its own effects (distortion, filter, phaser: its own state and
 * settings, nobody else's), added into s. A part is one core's for the block: this touches nothing shared */
static void fx_own(uint32_t t, const int32_t *in, uint32_t n, fx_sum_t *s)
{
    const uint8_t *on = t ? fx.ton[t - 1u] : fx.lon, *p;
    const uint8_t (*set)[3] = t ? fx.tp[t - 1u] : fx.lp;
    fx_own_t *o = &fx.own[t];
    uint32_t i, k;
    for (i = 0; i < n; i++) {
        int32_t x = in[i];
        if (on[FX_DIST]) {            /* gain into a soft clip (1.5 c - 0.5 c^3), a tone low-pass, a level */
            int32_t c, y;
            p = set[FX_DIST];
            /* the drive: a single note (about 2^19 here) is a quarter of the way to the ceiling at GAIN 0 and
             * far over it from the middle up; out again at about the level a chord comes in */
            c = sat16(((x >> 6) * (8 + p[0] * 5)) >> 3);
            y = (3 * c - mq15c(mq15c(c, c), c)) / 2;
            o->d_lp += mq15c((y << 6) - o->d_lp, 1500 + p[1] * 300);
            x = o->d_lp / 100 * p[2];
        }
        if (on[FX_FILTER]) {          /* low, band or high pass with resonance */
            int32_t fc, q, high = 0;
            p = set[FX_FILTER];
            fc = fx.cut[p[1] > 99 ? 99 : p[1]];
            q = 65536 - p[2] * 622;   /* damping: 2 (none) .. 0.1 */
            if (q > 62000 - fc)       /* this filter only stays stable while damping < 2 - f: at a high cutoff */
                q = 62000 - fc;       /* it gets less (a little resonance comes with it) */
            for (k = 0; k < 2u; k++) {
                o->f_low += mq15c(o->f_band, fc);
                high = x - o->f_low - mq15c(o->f_band, q);
                o->f_band += mq15c(high, fc);
                o->f_band = o->f_band > (1 << 27) ? 1 << 27 : o->f_band < -(1 << 27) ? -(1 << 27) : o->f_band;
                o->f_low = o->f_low > (1 << 27) ? 1 << 27 : o->f_low < -(1 << 27) ? -(1 << 27) : o->f_low;
            }
            x = p[0] == 0 ? o->f_low : p[0] == 1 ? o->f_band : high;
            x = x > (1 << 25) ? 1 << 25 : x < -(1 << 25) ? -(1 << 25) : x;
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
        if (!t)
            x = fx_open(x, &fx.mine, i);
        s->dry[i] += x;                   /* and as much of it into each shared effect as its own MIX says */
        if (on[FX_CHORUS])
            s->ch[i] += x / 100 * set[FX_CHORUS][2];
        if (on[FX_DELAY])
            s->dl[i] += x / 100 * set[FX_DELAY][2];
        if (on[FX_REVERB])
            s->rv[i] += x / 100 * set[FX_REVERB][2];
    }
}

/* ... and the sum of all parts through the shared effects (chorus, delay, reverb) into l[] and r[] */
static void fx_shared(const fx_sum_t *s, int32_t *l, int32_t *r, uint32_t n)
{
    const uint8_t *p;
    const uint32_t run_ch = fx.run[0], run_dl = fx.run[1], run_rv = fx.run[2];   /* (while any part has it on, sounding or not) */
    uint32_t i, k;
    for (i = 0; i < n; i++) {
        int32_t dry = s->dry[i], to_ch = s->ch[i], to_dl = s->dl[i], to_rv = s->rv[i], xl, xr, wet_ch = 0, wet_dl = 0;
        xl = xr = dry;
        if (run_ch) {                     /* a short delay swept by a sine, a quarter turn apart left and right */
            int32_t tap[2];
            p = fx.lp[FX_CHORUS];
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
            p = fx.lp[FX_DELAY];
            in = sat16((fx_open(to_dl, &fx.sh[1], i) + (fx.lon[FX_DELAY] ? wet_ch / 100 * p[2] : 0)) >> 8);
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
                fx.dl_buf[fx.dl_w++ & (DL_LEN - 1u)] = (int16_t)sat16((fx.dl_in + in) / 2 + fx_again(fx.dl_lp - fx.dl_hp, mq15c(g, g)));
                k2 = 0;
            } else {
                k2 = 1;
            }
            fx.dl_in = in;
            {                             /* (between two places: half way) */
                int32_t a = k2 ? fx.dl_now[0] : (fx.dl_was[0] + fx.dl_now[0]) / 2, b = k2 ? fx.dl_now[1] : (fx.dl_was[1] + fx.dl_now[1]) / 2;
                wet_dl = (a + b) << 7;
                xl += (a << 8) + (b << 6);
                xr += (b << 8) + (a << 6);
            }
        }
        if (run_rv) {                     /* ROOM, HALL, PLATE: how large, how long it rings and how dull it gets */
            static const int16_t FB0[3] = {26900, 24900, 25700}, FBR[3] = {40, 67, 57}, DAMP[3] = {13100, 9800, 3300};
            int32_t m, fb, y[RV_N], v[RV_N], sum = 0;
            uint32_t ty, w = fx.rv_w++;
            const uint16_t *len;
            p = fx.lp[FX_REVERB];
            ty = p[0] > 2 ? 2 : p[0];
            len = RV_LEN[ty];
            /* (a quarter of the level into it; the keys' chorus and delay go into the keys' reverb) */
            m = fx_open(to_rv + (fx.lon[FX_REVERB] ? (wet_ch + wet_dl) / 100 * p[2] : 0), &fx.sh[2], i) >> 10;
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
            for (k = 0; k < RV_N; k++)
                fx.rv_buf[k][w & (RV_LINE - 1u)] = (int16_t)sat16(m + v[k] - sum);
            xl += (y[0] - y[2] + y[4] - y[6]) * RV_OUT;   /* (lines of their own each side: left and right differ) */
            xr += (y[1] - y[3] + y[5] - y[7]) * RV_OUT;
        }
        l[i] = xl;
        r[i] = xr;
    }
    fx.mine.g += fx.mine.dir * (int32_t)n;
    for (k = 0; k < 3u; k++)
        fx.sh[k].g += fx.sh[k].dir * (int32_t)n;
}
