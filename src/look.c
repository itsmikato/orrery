/* SPDX-License-Identifier: GPL-3.0-only */
/* An instrument's look: the same solar system for all of them, in its own two colours, and one way to move that is
 * how the real thing moves (a string's orbits swing, a bell sends rings out, an organ's speaker turns). What moves,
 * and how far, is what sounds right now; silent, all stand still. A sound finds its look by its name, which is
 * one of the instruments' versions, so a copy of it that was edited and saved keeps it; any other sound has the plain one, white and blue. */
typedef struct {
    uint16_t hear, shape;                 /* the operators that are heard; the ones that shape them */
    uint8_t wave, far, fast;              /* the orbits swing like strings: how many waves, how far (1/4 px), how fast (Hz x 4) */
    uint8_t ring;                         /* a note sends a ring out: 1 from the middle, 2 from every operator heard */
    uint8_t hop;                          /* a note throws the operators outwards (px) */
    uint8_t spin;                         /* they go round while it sounds (how fast) */
    uint8_t tail;                         /* ... and draw a tail behind them (how long) */
    uint8_t rays;                         /* rays out of the middle, as loud as it is */
    uint8_t wow;                          /* a tape: all of them to and fro along their orbits, unsteadily (how far) */
    uint8_t halo;                         /* a glow round the middle that swells with the sound (how far, px) */
} look_t;
#ifdef BANK_SONGBOOK                      /* (the bank since 1.4; else the 1.3 bank's rows) */
static const look_t LOOKS[INSTR_N / INSTR_VER] = {   /* in the order of tools/instruments.py; no two move alike */
    {RGB(255, 190, 90),  RGB(255, 96, 70),   0, 0, 0,    2, 0, 0, 0, 0},     /* electric piano: a ring round every tine */
    {RGB(255, 244, 222), RGB(130, 150, 190), 12, 8, 34,  0, 3, 0, 0, 0},     /* piano: many short quick waves, a small hop */
    {RGB(196, 140, 255), RGB(255, 110, 200), 0, 0, 0,    0, 0, 30, 0, 0},    /* organ: the speaker turns */
    {RGB(255, 150, 70),  RGB(200, 90, 50),   4, 22, 30,  0, 0, 0, 0, 0},     /* guitar: strings */
    {RGB(255, 64, 84),   RGB(190, 60, 160),  2, 34, 14,  0, 0, 0, 0, 0},     /* electric bass: a thick string, slow and wide */
    {RGB(255, 60, 140),  RGB(120, 60, 255),  1, 40, 8,   1, 0, 0, 0, 0},     /* synth bass: one fat wave and a pulse out of the middle */
    {RGB(0, 226, 255),   RGB(0, 120, 210),   0, 0, 0,    0, 0, 16, 10, 0},   /* analog synth: round fast, tails */
    {RGB(255, 150, 220), RGB(120, 110, 255), 0, 0, 0,    0, 0, 6, 0, 0, 0, 22},   /* dream synth: a glow that swells, a slow turn */
    {RGB(255, 130, 170), RGB(160, 110, 240), 7, 12, 22,  0, 0, 3, 0, 0},     /* strings: a bowed section's waves */
    {RGB(126, 136, 255), RGB(76, 70, 200),   3, 18, 5,   0, 0, 4, 0, 0},     /* pad: slow wide waves */
    {RGB(240, 124, 84),  RGB(150, 84, 110),  0, 0, 0,    0, 0, 5, 8, 14},    /* lead: breath, a tail, short rays */
    {RGB(64, 232, 116),  RGB(20, 140, 120),  0, 0, 0,    2, 8, 0, 0, 0},     /* pluck: a hop and rings */
    {RGB(255, 80, 224),  RGB(130, 70, 255),  0, 0, 0,    0, 10, 0, 0, 12},   /* keys: a hop and a flash of rays */
    {RGB(255, 196, 176), RGB(224, 104, 150), 2, 20, 9,   0, 0, 0, 0, 0, 0, 9},    /* choir: the orbits breathe, a faint glow */
    {RGB(190, 255, 70),  RGB(0, 170, 130),   0, 0, 0,    1, 12, 12, 6, 0, 0, 16},   /* club: a beat pushes all of them out, on round they go, a light behind */
    {RGB(255, 214, 60),  RGB(255, 140, 30),  0, 0, 0,    0, 0, 0, 0, 30},    /* horns: rays */
    {RGB(236, 204, 150), RGB(176, 112, 96),  0, 0, 0,    0, 0, 2, 0, 0, 30, 0},   /* tape: the reel turns unsteadily */
    {RGB(196, 206, 140), RGB(124, 116, 150), 9, 7, 11,   0, 0, 0, 0, 0, 9, 0},    /* lo-fi: a worn tape's flutter */
    {RGB(206, 200, 255), RGB(0, 190, 170),   0, 0, 0,    1, 0, 34, 18, 0},   /* texture: far round, rings and tails */
    {RGB(255, 255, 255), RGB(255, 56, 48),   0, 0, 0,    1, 26, 0, 0, 0},    /* percussion: a ring from the middle, all thrown out */
    {RGB(255, 235, 190), RGB(255, 80, 52),   0, 0, 0,    1, 26, 0, 0, 0},    /* drum kit */
};
#else
static const look_t LOOKS[INSTR_N / INSTR_VER] = {   /* in the order of tools/instruments.py */
    {RGB(255, 190, 90),  RGB(255, 96, 70),   0, 0, 0,    2, 0, 0, 0, 0},   /* e-piano */
    {RGB(255, 244, 222), RGB(130, 150, 190), 12, 8, 34,  0, 3, 0, 0, 0},   /* piano */
    {RGB(196, 140, 255), RGB(255, 110, 200), 0, 0, 0,    0, 0, 30, 0, 0},   /* organ */
    {RGB(255, 150, 70),  RGB(200, 90, 50),   4, 22, 30,  0, 0, 0, 0, 0},   /* guitar */
    {RGB(255, 64, 84),   RGB(190, 60, 160),  2, 34, 14,  0, 0, 0, 0, 0},   /* bass */
    {RGB(255, 130, 170), RGB(160, 110, 240), 7, 12, 22,  0, 0, 3, 0, 0},   /* strings */
    {RGB(255, 214, 60),  RGB(255, 140, 30),  0, 0, 0,    0, 0, 0, 0, 30},   /* brass */
    {RGB(130, 245, 205), RGB(70, 170, 190),  0, 0, 0,    0, 0, 9, 14, 0},   /* wind */
    {RGB(176, 224, 90),  RGB(90, 160, 80),   0, 0, 0,    0, 16, 0, 0, 0},   /* mallets */
    {RGB(150, 215, 255), RGB(70, 120, 255),  0, 0, 0,    1, 0, 0, 0, 0},   /* bells */
    {RGB(0, 226, 255),   RGB(0, 120, 210),   0, 0, 0,    0, 0, 16, 10, 0},   /* lead: fast, a tail behind it */
    {RGB(126, 136, 255), RGB(76, 70, 200),   3, 18, 5,   0, 0, 4, 0, 0},   /* pad: slow wide waves */
    {RGB(64, 232, 116),  RGB(20, 140, 120),  0, 0, 0,    2, 8, 0, 0, 0},   /* pluck: a hop and a ring */
    {RGB(255, 255, 255), RGB(255, 56, 48),   0, 0, 0,    1, 26, 0, 0, 0},   /* drums: a ring from the middle, all thrown out */
    {RGB(255, 80, 224),  RGB(130, 70, 255),  0, 0, 0,    0, 10, 0, 0, 24},   /* stabs: rays and a hop */
    {RGB(226, 170, 90),  RGB(190, 70, 70),   6, 16, 38,  0, 4, 0, 0, 0},   /* world: short quick waves */
    {RGB(240, 124, 84),  RGB(150, 84, 110),  0, 0, 0,    0, 0, 5, 8, 14},   /* reeds: breath, short rays */
    {RGB(255, 196, 176), RGB(224, 104, 150), 2, 20, 9,   0, 0, 0, 0, 0},   /* voice: the orbits breathe */
    {RGB(196, 206, 140), RGB(124, 116, 150), 9, 7, 11,   0, 0, 2, 0, 0},   /* lo-fi: a worn tape's flutter */
    {RGB(206, 200, 255), RGB(0, 190, 170),   0, 0, 0,    1, 0, 34, 18, 0},   /* space: far round, rings and tails */
    {RGB(255, 235, 190), RGB(255, 80, 52),   0, 0, 0,    1, 26, 0, 0, 0},   /* FM kit */
};
#endif
static const look_t LOOK_PLAIN = {C_WHITE, C_BLUE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
#define STRIKES 4u
static struct {
    const look_t *now;
    uint32_t born, last, turn, ph;        /* the newest note seen; the last frame (ms); how far they have gone round; the strings' swing */
    uint32_t strike[STRIKES], next;       /* when notes were struck (ms, 0: none) */
    int32_t loud[6], most;                /* how loud each operator is (0..256), a little behind; the loudest */
} look = {.now = &LOOK_PLAIN};

/* how long a name is without the number at its end (one or two digits, a space before them if there is room): 0, it has none */
static uint32_t look_stem(const uint8_t *name)
{
    uint32_t n = 10, d = 0;
    while (n && name[n - 1u] == ' ')
        n--;
    while (n && d < 2u && name[n - 1u] >= '0' && name[n - 1u] <= '9')
        n--, d++;
    if (!d)
        return 0;
    while (n && name[n - 1u] == ' ')
        n--;
    return n;
}
static const look_t *look_of(const uint8_t *name)
{
    uint32_t i, k, n;
    for (i = 0; i < INSTR_N; i++) {
        for (k = 0; k < 10u && INSTR_VMEM[i][118u + k] == name[k]; k++)
            ;
        if (k == 10u)
            return &LOOKS[i / INSTR_VER];
    }
    n = look_stem(name);                  /* a copy with a number after its name (name_copy, src/app.c): "SOFT PLU 2" */
    for (i = 0; n && i < INSTR_N; i++) {
        const uint8_t *of = &INSTR_VMEM[i][118];
        for (k = 0; k < n && of[k] == name[k]; k++)
            ;
        if (k < n)
            continue;
        while (k < 8u && of[k] == ' ')
            k++;
        if (k == 8u)                      /* (all of its first eight letters: those a copy keeps) */
            return &LOOKS[i / INSTR_VER];
    }
    return &LOOK_PLAIN;
}
/* a frame on: what sounds (the keys' notes only) moves the picture */
static void look_tick(const uint8_t *name, uint32_t now, int still)
{
    uint32_t i, born = look.born, dt = now - look.last > 100u ? 100u : now - look.last, most = 0;
    const look_t *was = look.now;
    look.now = look_of(name);
    if (look.now != was)                  /* (another instrument: its operators stand where they belong) */
        look.turn = 0;
    look.last = now;
    for (i = 0; i < SYN_VOICES; i++)
        if (syn.v[i].n.live && !syn.v[i].part && (int32_t)(syn.v[i].born - born) > 0)
            born = syn.v[i].born;
    if (born != look.born && !still)
        look.strike[look.next++ % STRIKES] = now ? now : 1u;
    look.born = born;
    for (i = 0; i < 6u; i++) {
        int32_t lv = ((syn.op_level[5u - i] >> 20) - 120) * 256 / 96;   /* (the top ~45 dB) */
        lv = still || lv < 0 ? 0 : lv > 256 ? 256 : lv;
        look.loud[i] += (lv - look.loud[i]) / (lv > look.loud[i] ? 1 : 3);
        if ((uint32_t)look.loud[i] > most)
            most = (uint32_t)look.loud[i];
    }
    look.most = (int32_t)most;
    look.turn += look.now->spin * most * dt * 450u;   /* (it runs out as the sound does) */
    look.ph += look.now->fast * dt * 1073742u;
    for (i = 0; i < STRIKES; i++)
        if (look.strike[i] && now - look.strike[i] > 1600u)
            look.strike[i] = 0;
}
/* the colour c at a fifteenths of its light */
static uint16_t look_dim(uint16_t c, int32_t a) { return g_mix(C_BLACK, c, a < 0 ? 0u : a > 15 ? 15u : (uint32_t)a); }
/* how far an orbit swings out at a place on it (1/16 px); loud: how loud its operators are */
static int32_t look_swing(uint32_t ph, int32_t loud)
{
    const look_t *l = look.now;
    if (!l->wave || loud <= 0)
        return 0;
    return g_sin(ph * l->wave) / 256 * (g_sin(look.ph) / 256) / 128 * l->far * loud / 8192;
}
/* a tape: how far all of them are along their orbits from where they belong (a turn is 2^32): slowly to and fro and
 * a quicker flutter on top, as far as it is loud */
static uint32_t look_wow(uint32_t now)
{
    if (!look.now->wow || look.most <= 0)
        return 0;
    return (uint32_t)((g_sin(now * 2576980u) / 64 + g_sin(now * 9878424u) / 160) * look.now->wow * look.most / 256 * 6800);
}
/* how far the last note has thrown the operators out (1/16 px): out, and back in two smaller hops */
static int32_t look_hop(uint32_t now)
{
    uint32_t i, t = 10000u;
    int32_t a;
    for (i = 0; i < STRIKES; i++)
        if (look.strike[i] && now - look.strike[i] < t)
            t = now - look.strike[i];
    if (!look.now->hop || t >= 480u)
        return 0;
    a = g_sin(t % 160u * 13421773u);      /* (half a turn in 160 ms) */
    return (a < 0 ? -a : a) / 64 * look.now->hop / 32 >> (t / 160u);
}
