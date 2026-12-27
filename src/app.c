/* SPDX-License-Identifier: GPL-3.0-only */
/* The firmware's one loop: read the panel, play, draw. One FM sound. The screen is three fixed zones:
 *   top     the four values of KNOB 1..4, left to right, each in its knob's colour
 *   middle  the page's picture
 *   bottom  what just happened (left: SAVED, PLAY), the sound's number and name (right)
 * A page is a row of PAGES: its button, its four values, its picture. A value is a row of VALUES:
 * its label and range; val_get / val_set say where it lives.
 *   HOME  TONE FEED ATTACK RELEASE     the sound as a whole
 *   EDIT  RATIO FINE LEVEL DETUNE      the operator SELECT picks
 *   ENV   ATTACK DECAY SUSTAIN RELEASE that operator's envelope
 *   LFO   RATE SHAPE PITCH LEVEL       the slow wave that moves the pitch (vibrato) and the level (tremolo)
 *   FX    three values of the effect SELECT picks (six in a chain); SEL switches it on and off
 *   ARP   MODE OCTAVES RATE GATE       the arpeggiator: the button turns it on, again off
 *   SEQ   PATTERN RATE GATE LENGTH     the sequencer: the button turns it on, again off; PLAY, REC
 *   GLO   TEMPO SWING GLIDE TRANSPOSE  the instrument, whatever the sound (GLIDE on: one note at a time); SELECT: TOUCH,
 *                                      how the keys feel (LIGHT MEDIUM HEAVY, FIXED: every note as loud)
 * On every page: PRESETS the sound, ALGORITHM the algorithm (its picture shown for a second where the page
 * has another), OCT- / OCT+ the keys' octave (both: back to the middle; shown for a second). SELECT picks which one a page is
 * about (the operator, the step); SEL switches that one off and on (ARP: HOLD, the keys collect notes; again,
 * LOOP, they go round while the keys play over them). ARP and SEQ go on under the other pages: held, off.
 * PLAY / STOP starts and stops whichever of the two is on (the arpeggiator keeps its notes). FX is lit while
 * any effect is on; held, it switches them all off. SEQ, stopped: REC held empties the pattern. SAVE held
 * while switching on: the factory's sounds again. SAVE held: the sound, with its effects, into its place
 * (a built-in instrument goes to your first empty place in 129..256), the patterns and
 * GLO's settings with it.
 * At power-on the start-up screen for two seconds, or until the first touch. The battery: bottom right. */
#define Y_FOOT 222
#define PIC_CX 120                        /* the picture's centre */
#define PIC_CY 132
#define SEQ_CY 121                        /* ... the looper's and ARP's: as high as HOME's, their values are a thin strip too */
#define PLAYED() (app.page == PG_HOME || app.page == PG_SEQ || app.page == PG_ARP || app.page == PG_FX)   /* the pages to play on: the picture first; the others: the numbers */

enum { PG_HOME, PG_EDIT, PG_ENV, PG_LFO, PG_FX, PG_ARP, PG_SEQ, PG_GLO, NPAGES };
enum { V_TONE, V_FEED, V_ATTACK, V_RELEASE,        /* the sound */
       V_RATIO, V_FINE, V_LEVEL, V_DETUNE,          /* the selected operator */
       V_OATK, V_ODEC, V_OSUS, V_OREL,              /* its envelope */
       V_LRATE, V_LSHAPE, V_LPITCH, V_LLEVEL,       /* the LFO */
       V_AMODE, V_AOCT, V_ARATE, V_AGATE,           /* the arpeggiator */
       V_SPAT, V_SRATE, V_SGATE, V_SLEN,            /* the sequencer */
       V_TEMPO, V_SWING, V_GLIDE, V_TRANS,          /* the instrument */
       V_FX1, V_FX2, V_FX3, V_FXFOR, NVALUES,       /* the selected effect's three (their names: FX_INFO), and whom it is for */
       V_NONE = 255 };                              /* a knob with nothing on this page */
typedef struct { const char *label; int16_t lo, hi; uint8_t sign; const char *const *names; } value_t;
static const char *const N_SHAPE[] = {"TRI", "SAW-", "SAW+", "SQR", "SIN", "S&H"};
static const char *const N_FXFOR[] = {"TRACK 1", "TRACK 2", "TRACK 3", "TRACK 4", "ALL"};
static const value_t VALUES[NVALUES] = {
    {"TONE", -64, 63, 1}, {"FEED", 0, 7, 0}, {"ATTACK", -50, 50, 1}, {"RELEASE", -50, 50, 1},
    {"RATIO", 0, 31, 0}, {"FINE", 0, 99, 0}, {"LEVEL", 0, 99, 0}, {"DETUNE", -7, 7, 1},
    {"ATTACK", 0, 99, 0}, {"DECAY", 0, 99, 0}, {"SUSTAIN", 0, 99, 0}, {"RELEASE", 0, 99, 0},
    {"RATE", 0, 99, 0}, {"SHAPE", 0, 5, 0, N_SHAPE}, {"PITCH", 0, 99, 0}, {"LEVEL", 0, 99, 0},
    {"MODE", 0, AM_COUNT - 1, 0, N_AMODE}, {"OCT", 1, 4, 0}, {"RATE", 0, 5, 0, N_RATE}, {"GATE", 20, 100, 0},
    {"STEP", 1, SEQ_LONG, 0}, {"RATE", 0, 5, 0, N_RATE}, {"GATE", 20, 100, 0}, {"LENGTH", -1, 3, 0, N_BARS},
    {"TEMPO", 30, 300, 0}, {"SWING", 50, 75, 0}, {"GLIDE", 0, 99, 0}, {"TRANSP", -12, 12, 1},
    {"", 0, 100, 0}, {"", 0, 100, 0}, {"", 0, 100, 0}, {"FOR", 0, SEQ_TRACKS, 0, N_FXFOR},
};
static void draw_sound(void);
static void app_track(uint32_t to);
static void fx_let_go(void);
static void cmp_let_go(void);
static void app_say(const char *word, uint16_t col);
static const char *const FEEL_NAME[TOUCH_FEELS] = {"LIGHT", "MEDIUM", "HEAVY", "FIXED"};   /* the TOUCH setting */
static void draw_env(void);
static void draw_lfo(void);
static void draw_glo(void);
static void draw_fx(void);
/* the effects, in the chain's order: the name, the short name under its point, its three values' names; a
 * first value that is a type has its three names */
static const char *const N_FTYPE[] = {"LOW", "BAND", "HIGH"}, *const N_RTYPE[] = {"ROOM", "HALL", "PLATE"};
static const struct { const char *name, *tag, *label[3]; const char *const *types; } FX_INFO[FX_ALL_N] = {
    {"DISTORTION", "DIST", {"GAIN", "TONE", "LEVEL"}, 0},
    {"FILTER", "FILT", {"TYPE", "CUTOFF", "RESO"}, N_FTYPE},
    {"PHASER", "PHAS", {"RATE", "DEPTH", "MIX"}, 0},
    {"CHORUS", "CHOR", {"RATE", "DEPTH", "MIX"}, 0},
    {"DELAY", "DLY", {"TIME", "REPEAT", "MIX"}, 0},
    {"REVERB", "REV", {"TYPE", "DECAY", "MIX"}, N_RTYPE},
    {"PUMP", "PUMP", {"DEPTH", "TIME", ""}, 0},   /* (ALL's only) */
};
static void draw_arp(void);
static void draw_seq(void);
typedef struct { uint8_t button; uint8_t value[4]; void (*picture)(void); } page_t;
static const page_t PAGES[NPAGES] = {
    {B_HOME, {V_TONE, V_FEED, V_ATTACK, V_RELEASE}, draw_sound},
    {B_EDIT, {V_RATIO, V_FINE, V_LEVEL, V_DETUNE}, draw_sound},
    {B_ENV, {V_OATK, V_ODEC, V_OSUS, V_OREL}, draw_env},
    {B_LFO, {V_LRATE, V_LSHAPE, V_LPITCH, V_LLEVEL}, draw_lfo},
    {B_FX, {V_FX1, V_FX2, V_FX3, V_FXFOR}, draw_fx},
    {B_ARP, {V_AMODE, V_AOCT, V_ARATE, V_AGATE}, draw_arp},
    {B_SEQ, {V_SPAT, V_SRATE, V_SGATE, V_SLEN}, draw_seq},
    {B_GLO, {V_TEMPO, V_SWING, V_GLIDE, V_TRANS}, draw_glo},
};

/* what is kept while the instrument is off: the instrument's settings, the patterns, and 256 places for
 * sounds: 1..105 hold the instruments, 106..128 can hold older sounds after migration, 129..256 are yours.
 * The settings and the patterns come first, the sounds after them, so that saving a sound changes only the
 * piece it lies in. */
#define NSLOTS 256u
typedef struct {
    uint8_t patch[FP_SIZE];
    int8_t tone, attack, release;
    uint8_t fx_on;                        /* bits 0..5: effects, bit 6: FM kit */
    uint8_t fx_p[FX_N][3];
    uint8_t used;                         /* one of yours that holds a sound (the factory's: always) */
} sound_t;
#define STORE_MAGIC 0x4F524232u           /* "ORB2": another layout takes another number */
static struct {
    uint32_t magic;
    uint16_t tempo;
    uint8_t swing, glide;
    int8_t transpose;
    uint8_t arp_mode, arp_oct, arp_rate, arp_gate, seq_rate, seq_gate, voice;
    seq_pattern_t pat[SEQ_PATTERNS];
    sound_t sound[NSLOTS];
    /* the sequencer's tracks, after everything a store had before them (one without them reads as none here, and
     * nothing in it moves): the track picked, which ones have a sound of their own and that sound, and room for
     * longer tracks: the steps after the first sixteen (those are pat[0..3]) and the tracks' lengths */
    struct {
        uint32_t magic;                   /* TRK_MAGIC */
        uint8_t picked, own, spare[2];    /* spare[0]: the picked track's entry is the keys' sound; spare[1]: the loop in bars */
        struct { sound_t s; uint8_t voice, op_off; } t[SEQ_TRACKS];   /* (laid out as kept_t) */
        seq_step_t more[SEQ_TRACKS][SEQ_MORE];
        uint8_t len[SEQ_TRACKS];
        uint8_t rate[SEQ_TRACKS];         /* each track's rate + 1 (anything else: the one rate there was, seq_rate) */
    } trk;
} store;
#define TRK_FREE 0x40u                    /* in picked: LENGTH is FREE while the loop is empty (1.4.1 and before read past it) */
#define TRK_MAGIC 0x54524B32u             /* "TRK2" (TRK1: tracks of 64 steps, each its own length; never on a device) */
/* the layout before ("ORB1": 128 places, a saved sound took the factory's place), read once to carry it over */
#define STORE1_MAGIC 0x4F524231u
typedef struct {
    uint8_t patch[FP_SIZE];
    int8_t tone, attack, release;
    uint8_t fx_on;
    uint8_t fx_p[FX_N][3];
} sound1_t;
typedef struct {
    uint16_t tempo;
    uint8_t swing, glide;
    int8_t transpose;
    uint8_t arp_mode, arp_oct, arp_rate, arp_gate, seq_rate, seq_gate, voice;
} tail1_t;
typedef struct {
    uint32_t magic;
    sound1_t sound[STOCK_VOICES];
    seq_pattern_t pat[SEQ_PATTERNS];
    tail1_t tail;
} store1_t;

static struct {
    uint8_t base[FP_SIZE];                /* the sound as loaded and edited (the macros not in it) */
    uint8_t voice;                        /* the place the sound is from: 0..127 the factory's, 128..255 yours */
    uint8_t page;
    uint8_t op;                           /* the operator SELECT picked, 0..5 = OP 1..6 */
    int8_t octave;
    int8_t tone, attack, release;         /* HOME's macros */
    uint8_t glide;
    int8_t transpose;                     /* semitones */
    uint8_t op_off;                       /* bit i: OP i + 1 is switched off (SEL) */
    uint8_t kit;                          /* KIT_FLAG or zero */
    uint8_t fx_sel;                       /* FX: the effect SELECT picked */
    uint8_t fx_all;                       /* ... KNOB 4: it is ALL's (fx.all_on, all_p), not the sound's in the hands */
    uint8_t fx_to;                        /* ... turned to that track + 1, which is picked as soon as the knob rests (0: none) */
    uint32_t fx_to_at;                    /* ... turned last then (ms) */
    uint32_t fx_down;                     /* ... SEL switched the effect and is still down, since then (ms; 0: no); */
    uint8_t fx_down_all;                  /* ... whose effect that was: ALL's */
    uint32_t k_at[4];                     /* when each of the four knobs last moved (ms): turned fast they take larger steps */
    uint32_t vals_until;                  /* EDIT, ENV: another operator was picked; GLO: just opened: the four numbers until then (ms) */
    uint32_t cmp_t0;                      /* HOME: SEL held since (ms; 0: not, 1: done or something else): */
    uint8_t cmp;                          /* ... the sound as it was before it was edited is in the hands (cmp_mine: as it is) */
    uint8_t cursor;                       /* SEQ: the step SELECT picked */
    uint8_t rec, rec_open;                /* SEQ: recording (1 REC: as it is played, 2 STEP: key by key); a step is taking the keys held now */
    uint32_t rec_from;                    /* ... and where the loop was when it began */
    uint32_t sel_t0;                      /* ARP: SEL held since (0: not, 1: done) */
    const char *say;                      /* a state just changed by hand: its word, large over the picture for a moment ... */
    uint32_t say_at;                      /* ... since when (ms, 0: nothing) */
    uint16_t say_col;
    uint32_t glo_ms, glo_key_ms;          /* GLO's picture: when it was last drawn; when a key was last played */
    int32_t glo_pitch;                    /* ... where GLIDE's note is on the scale: semitones from the middle, Q8 */
    int8_t glo_key;                       /* ... the key played last, in semitones from the keyboard's middle */
    uint8_t take_open;                    /* ... what the track held before this recording is kept (take, below) */
    uint8_t sel_did, sel_at;              /* SEQ: what pressing SEL did (2 a step off or on: sel_at) or does when let go (1 silent or back): not, when it was held for SEL + REC, SELECT or a key */
    uint32_t swallow;                     /* the keys pressed with SEL held, for a track: until they are up they are no notes */
    uint8_t rec_step, rec_was;            /* ... which one; what REC was before its last press */
    uint32_t alg_until;                   /* ALGORITHM turned: the sound's picture until then (ms) */
    uint32_t oct_until;                   /* OCT- / OCT+ pressed: the octave in the picture's place until then */
    uint8_t hot;                          /* the knob (0..3) turned last; until hot_until (ms) it counts as being */
    uint32_t hot_until;                   /* turned: its value and its part of the picture stand out */
    uint8_t still;                        /* (the tests) what moves by itself stands still: the moon, the drift */
    uint32_t touched;                     /* when the panel was last touched (ms) */
    uint32_t sounded;                     /* when a note was last on (ms; looked at once a frame) */
    int32_t swing, push;                  /* the operators on their orbits: how far ALGORITHM has pushed them, and how fast they go */
    uint8_t battery, usb_power;           /* 0 .. 3; a computer powers it */
    uint32_t low_until;                   /* the battery just ran low: said in the picture's place until then (ms) */
    uint32_t boot_until;                  /* the start-up screen until then (ms); a key or a button ends it */
    uint32_t mode_t0;                     /* ARP or SEQ: when it went down (0: up, 1: done) */
    uint32_t fx_t0;                       /* FX: the same */
    uint32_t draw_ms, draws;              /* drawing: ms in all, frames */
    uint32_t boot_ms;                     /* when it was switched on */
    uint8_t reset_watch;                  /* SAVE has been down since then: held 1.5 s, the factory's sounds come back */
    uint32_t note_until;                  /* a word in the footer until then (ms): */
    const char *note;                     /* "cleared", "factory reset" */
    uint32_t rec_t0;                      /* REC: when it went down (0: up, 1: done) */
    uint8_t bank_hi, bank_lo;             /* bank select from MIDI, CC 0 and CC 32: either at 1 is the places 129..256 */
    uint32_t imp_until;                   /* sounds just came from a computer: said in the picture's place until then */
    uint8_t imp_msg, imp_n, imp_lo, imp_hi; /* 0 loaded (how many, the first and last place), 1 failed, 2 no room, 3 heard */
    int8_t env_dr[6], env_dl[6];          /* each operator's envelope as the sound came: how its second decay differs from
                                           * its first (rate), and the level between them from the held one (app_env_keep) */
    uint8_t ver[INSTR_N / INSTR_VER];     /* the version each instrument was last in */
    uint32_t ver_t0;                      /* another sound was just picked: its name larger from then (ms; 0: no) */
    uint32_t pre_t0;                      /* PRESETS just chose another sound: its picture arrives from then (ms; 0: none) */
    uint32_t save_t0, saved_until;        /* SAVE: when it went down (0: up, 1: done); "SAVED" until then */
    uint32_t seq_saved_until;             /* SAVE on the SEQ page: "SEQUENCE SAVED" until then */
    uint32_t loud_ms;                     /* when something was last heard (ms; the audio context says it) */
    uint8_t key_note[NKEYS];              /* the note each held key started */
    uint8_t arp_got;                      /* something of the arpeggio was recorded since REC was switched on */
    uint8_t arp_was;                      /* the notes the arpeggiator let go as REC was pressed, while it is down */
    uint8_t key_live[NKEYS];              /* that key plays its note itself (not the arpeggiator's) */
    uint32_t keys;
    uint32_t buttons;
    uint32_t drawn;                       /* when the last frame was begun (ms) */
} app;

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* operator i (0: OP 1) of a patch: its 21 bytes (the patch holds the sixth first) */
static uint8_t *op_bytes(uint8_t *p, uint32_t i) { return p + (5u - i) * FP_OP; }
static uint32_t carriers(uint32_t alg)    /* bit i: OP i + 1 is a carrier */
{
    uint32_t c = fm6_carriers(alg), r = 0, i;
    for (i = 0; i < 6u; i++)
        r |= ((c >> (5u - i)) & 1u) << i;
    return r;
}
/* m[i]: the operators (bit j: OP j + 1) that modulate OP i + 1 in algorithm alg; returns the operator
 * with the feedback loop (0..5) */
static uint32_t routes(uint32_t alg, uint8_t *m)
{
    const uint8_t *f = FM6_ALG[alg & 31u];
    uint8_t bus[4] = {0, 0, 0, 0};
    uint32_t k, fb = 0;
    for (k = 0; k < 6u; k++) {
        uint32_t op = 5u - k, in = (f[k] >> 4) & 3u, o = f[k] & 3u;
        m[op] = in ? bus[in] : 0u;
        bus[o] = (uint8_t)(((f[k] & FM6_OADD) ? bus[o] : 0u) | 1u << op);
        if ((f[k] & 0xC0u) == 0xC0u)      /* (the operator the core feeds back: fm6_core_render tests the same two bits) */
            fb = op;
    }
    return fb;
}

/* LENGTH is FREE: the loop is empty and stands still (and is not filled in STEP), or its first recording runs (free_begin) */
static uint32_t seq_free(void)
{
    return play.open || (play.free && !play.playing && app.rec != 2u && seq_empty());
}

/* FX: whose effects the page is about, the sound's in the hands (the picked track's) or ALL's */
static uint8_t *fx_ons(void) { return app.fx_all ? fx.all_on : fx.on; }
static uint8_t *fx_ps(void) { return app.fx_all ? fx.all_p[app.fx_sel] : fx.p[app.fx_sel]; }
/* what KNOB k + 1 sets on this page (PUMP has two values) */
static uint32_t page_value(uint32_t k)
{
    uint32_t id = PAGES[app.page].value[k];
    return id == V_FX3 && app.fx_sel == FX_PUMP ? V_NONE : id;
}
static uint32_t fx_lit(void) { return fx_ons()[app.fx_sel]; }
/* a value: where it lives. The envelope's times are shown as times (0 at once .. 99 slowest): the patch
 * holds rates, the other way round. DECAY is rates 2 and 3, SUSTAIN levels 2 and 3: one slope, one level */
static int32_t val_get(uint32_t id)
{
    const uint8_t *o = op_bytes(app.base, app.op);
    switch (id) {
    case V_TONE: return app.tone;
    case V_FEED: return app.base[FP_FB] & 7;
    case V_ATTACK: return app.attack;
    case V_RELEASE: return app.release;
    case V_RATIO: return o[FP_FC] & 31;
    case V_FINE: return o[FP_FF] % 100;
    case V_LEVEL: return o[FP_OL] % 100;
    case V_DETUNE: return (int32_t)(o[FP_DET] & 15) - 7;
    case V_OATK: return 99 - o[FP_R1] % 100;
    case V_ODEC: return 99 - o[FP_R1 + 1] % 100;
    case V_OSUS: return o[FP_L1 + 2] % 100;
    case V_OREL: return 99 - o[FP_R1 + 3] % 100;
    case V_LRATE: return app.base[FP_LFS] % 100;
    case V_LSHAPE: return app.base[FP_LFW] % 6;
    case V_LPITCH: return app.base[FP_LPMD] % 100;
    case V_LLEVEL: return app.base[FP_LAMD] % 100;
    case V_AMODE: return play.arp_mode;
    case V_AOCT: return play.arp_oct;
    case V_ARATE: return play.arp_rate;
    case V_AGATE: return play.arp_gate;
    case V_SPAT: return app.cursor + 1;   /* (SEQ's first value: the step the cursor is on) */
    case V_SRATE: return play.trate[play.pattern % SEQ_TRACKS];   /* (the picked track's) */
    case V_SGATE: return play.seq_gate;
    case V_SLEN: return seq_free() ? -1 : clampi((int32_t)play.bars - 1, 0, 3);   /* the loop: 1, 2, 3, 4 bars; FREE */
    case V_TEMPO: return play.tempo;
    case V_SWING: return play.swing;
    case V_GLIDE: return app.glide;
    case V_TRANS: return app.transpose;
    case V_FXFOR: return app.fx_to ? app.fx_to - 1 : app.fx_all ? (int32_t)SEQ_TRACKS : play.pattern;
    default: return fx_ps()[id - V_FX1];
    }
}
static void val_set(uint32_t id, int32_t v)
{
    uint8_t *o = op_bytes(app.base, app.op);
    v = clampi(v, VALUES[id].lo, id == V_FX1 && FX_INFO[app.fx_sel].types ? 2 : id == V_FX2 && app.fx_sel == FX_FILTER ? 99 : VALUES[id].hi);
    switch (id) {
    case V_TONE: app.tone = (int8_t)v; break;
    case V_FEED: app.base[FP_FB] = (uint8_t)v; break;
    case V_ATTACK: app.attack = (int8_t)v; break;
    case V_RELEASE: app.release = (int8_t)v; break;
    case V_RATIO: o[FP_FC] = (uint8_t)v; break;
    case V_FINE: o[FP_FF] = (uint8_t)v; break;
    case V_LEVEL: o[FP_OL] = (uint8_t)v; break;
    case V_DETUNE: o[FP_DET] = (uint8_t)(v + 7); break;
    case V_OATK: o[FP_R1] = (uint8_t)(99 - v); break;
    /* a DX7 envelope decays in two steps, by way of a level between (that step makes the echoes and swells some
     * sounds have). DECAY and SUSTAIN move both steps together and keep what the sound has between them */
    case V_ODEC:
        o[FP_R1 + 1] = (uint8_t)(99 - v);
        o[FP_R1 + 2] = (uint8_t)clampi(99 - v + app.env_dr[app.op], 0, 99);
        break;
    case V_OSUS:
        o[FP_L1 + 2] = (uint8_t)v;
        o[FP_L1 + 1] = (uint8_t)clampi(v + app.env_dl[app.op], 0, 99);
        break;
    case V_OREL: o[FP_R1 + 3] = (uint8_t)(99 - v); break;
    case V_LRATE: app.base[FP_LFS] = (uint8_t)v; break;
    case V_LSHAPE: app.base[FP_LFW] = (uint8_t)v; break;
    case V_LPITCH:                        /* a depth only sounds through the patch's sensitivities: if the sound */
        app.base[FP_LPMD] = (uint8_t)v;   /* has none set, give it some, so the knob always does something */
        if (v && !(app.base[FP_LPMS] & 7u))
            app.base[FP_LPMS] = 3;
        break;
    case V_LLEVEL: {
        uint32_t i, any = 0, car = carriers(app.base[FP_ALG]);
        app.base[FP_LAMD] = (uint8_t)v;
        for (i = 0; i < 6u; i++)
            any |= op_bytes(app.base, i)[FP_AMS] & 3u;
        for (i = 0; i < 6u && v && !any; i++)   /* (none: the carriers, so it is a tremolo) */
            if ((car >> i) & 1u)
                op_bytes(app.base, i)[FP_AMS] = 2;
        break;
    }
    case V_AMODE: play.arp_mode = (uint8_t)v; break;
    case V_AOCT: play.arp_oct = (uint8_t)v; break;
    case V_ARATE: play.arp_rate = (uint8_t)v; break;
    case V_AGATE: play.arp_gate = (uint8_t)v; break;
    case V_SPAT:                          /* the cursor, within the track's length */
        app.cursor = (uint8_t)clampi(v - 1, 0, (int32_t)play.pat[play.pattern].len - 1);
        app.rec_open = 0;
        break;
    case V_SRATE:                         /* the picked track's rate: how finely it divides the loop */
        play.trate[play.pattern % SEQ_TRACKS] = (uint8_t)v;
        seq_relen();
        if (app.cursor >= play.pat[play.pattern].len)
            app.cursor = (uint8_t)(play.pat[play.pattern].len - 1u);
        break;
    case V_SGATE: play.seq_gate = (uint8_t)v; break;
    case V_SLEN:                          /* the loop's length, every track's */
        if (play.open)                    /* (its first recording is what makes it) */
            break;
        if (v < 0) {                      /* below one bar: FREE, while there is no loop */
            play.free |= !play.playing && app.rec != 2u && seq_empty();
            break;
        }
        if (seq_free())                   /* up from FREE: a loop as long as this says */
            play.free = 0;
        play.bars = (uint8_t)(v + 1);
        seq_relen();
        if (app.cursor >= play.pat[play.pattern].len)
            app.cursor = (uint8_t)(play.pat[play.pattern].len - 1u);
        break;
    case V_TEMPO: play.tempo = (uint16_t)v; break;
    case V_SWING: play.swing = (uint8_t)v; break;
    case V_GLIDE: app.glide = (uint8_t)v; break;
    case V_TRANS: app.transpose = (int8_t)v; break;
    case V_FXFOR:                         /* ALL at once; a track when the knob rests: the ones on the way there are not picked */
        fx_let_go();
        if (play.open && v < (int32_t)SEQ_TRACKS)
            v = play.pattern;
        app.fx_all = v == (int32_t)SEQ_TRACKS;
        app.fx_to = app.fx_all || (uint32_t)v == play.pattern ? 0u : (uint8_t)(v + 1);
        app.fx_to_at = hal_ms();
        if (!app.fx_all && app.fx_sel >= FX_N)   /* (PUMP is ALL's) */
            app.fx_sel = FX_N - 1;
        break;
    default: fx_ps()[id - V_FX1] = (uint8_t)v; break;
    }
}
/* as shown (b holds 12): RATIO 0 is a half, a fixed-frequency operator shows its decade in Hz */
static void val_text(uint32_t id, char *b)
{
    int32_t v = val_get(id);
    if (id == V_RATIO && op_bytes(app.base, app.op)[FP_MODE]) {
        static const char *const HZ[4] = {"1Hz", "10Hz", "100Hz", "1kHz"};
        strcpy(b, HZ[v & 3]);
    } else if (id == V_RATIO && !v) {
        strcpy(b, "0.5");
    } else if (id == V_FX1 && FX_INFO[app.fx_sel].types) {
        strcpy(b, FX_INFO[app.fx_sel].types[v > 2 ? 2 : v]);
    } else if (id == V_FX2 && app.fx_sel == FX_FILTER) {      /* the cutoff in Hz: "850", "2.4k", "12k" */
        uint32_t hz = fx_cut_hz((uint32_t)v);
        if (hz < 1000u) {
            g_int(b, (int32_t)hz);
        } else {
            g_int(b, (int32_t)(hz / 1000u));
            if (hz < 10000u) {
                strcat(b, ".");
                g_int(b + strlen(b), (int32_t)(hz % 1000u / 100u));
            }
            strcat(b, "k");
        }
    } else if (id == V_FXFOR && !(play.mode & PM_SEQ) && v < (int32_t)SEQ_TRACKS) {
        strcpy(b, "SOUND");               /* (no looper: the sound in the hands, or all there is to hear) */
    } else if (VALUES[id].names) {
        strcpy(b, VALUES[id].names[v - VALUES[id].lo]);
    } else {
        b[0] = VALUES[id].sign && v > 0 ? '+' : 0;
        g_int(b + (VALUES[id].sign && v > 0), v);
    }
}

/* the sound that plays: the edited patch, ATTACK and RELEASE on its carriers, TONE on its modulators */
static void sound_bake(uint8_t *p, const uint8_t *base, int32_t attack, int32_t release, uint32_t op_off)
{
    uint32_t i, car;
    memcpy(p, base, FP_SIZE);
    car = carriers(p[FP_ALG]);
    for (i = 0; i < 6u; i++) {
        uint8_t *o = op_bytes(p, i);
        if ((car >> i) & 1u) {
            o[FP_R1] = (uint8_t)clampi(o[FP_R1] - attack, 0, 99);
            o[FP_R1 + 3] = (uint8_t)clampi(o[FP_R1 + 3] - release, 0, 99);
        }
        if ((op_off >> i) & 1u) {     /* switched off: no level at any stage (level 0 alone still ticks) */
            o[FP_OL] = 0;
            memset(o + FP_L1, 0, 4);
        }
    }
}
static void app_bake(uint8_t *p) { sound_bake(p, app.base, app.attack, app.release, app.op_off); }
static void app_apply(void)
{
    uint8_t p[FP_SIZE];
    app_bake(p);
    p[FP_ALG] |= app.kit;
    syn_set_patch(p, app.tone * 24);
    syn.glide = app.glide;
}

/* a sound has just become the one being played: remember the shape of each operator's envelope between its
 * two decay steps, for DECAY and SUSTAIN to keep */
static void app_env_keep(void)
{
    uint32_t k;
    for (k = 0; k < 6u; k++) {
        const uint8_t *o = op_bytes(app.base, k);
        app.env_dr[k] = (int8_t)((int32_t)(o[FP_R1 + 2] % 100) - (int32_t)(o[FP_R1 + 1] % 100));
        app.env_dl[k] = (int8_t)((int32_t)(o[FP_L1 + 1] % 100) - (int32_t)(o[FP_L1 + 2] % 100));
    }
}

/* FX: SEL switches the effect at once. Let go within FX_TAP it stays switched; held longer it goes back: on for a
 * moment (or off for one). What is in DELAY and REVERB rings on either way */
#define FX_TAP 350u
static void fx_flip(uint32_t all)
{
    uint8_t *on = all ? fx.all_on : fx.on;
    fx.tail |= (uint8_t)(1u << app.fx_sel);
    on[app.fx_sel] ^= 1u;                 /* (after the bit: the audio may come in between) */
}
static void fx_let_go(void)               /* SEL is up, or something else is about to change what it switched */
{
    if (app.fx_down && (int32_t)(hal_ms() - app.fx_down) >= (int32_t)FX_TAP)
        fx_flip(app.fx_down_all);
    app.fx_down = 0;
}
static void fx_pick(void)                 /* KNOB 4 has come to rest: that track */
{
    uint32_t to = app.fx_to;
    app.fx_to = 0;
    if (!to || play.open)                 /* (a free recording stays on its track) */
        return;
    app.take_open = 0;                    /* (as SELECT does on SEQ) */
    app_track(to - 1u);
    app.cursor = 0;
    app.rec_open = 0;
}

static void app_load(uint32_t voice)
{
    const sound_t *sd;
    uint32_t f;
    if (!app.fx_down_all)
        app.fx_down = 0;                  /* (another sound, with its own effects) */
    fx.tail = 0;
    app.voice = (uint8_t)(voice % NSLOTS);
    if (!store.sound[app.voice].used)
        app.voice = 0;                    /* (an empty place: nothing to load) */
    app.cmp = 0;
    if (app.voice < INSTR_N)
        app.ver[app.voice / INSTR_VER] = app.voice % INSTR_VER;
    sd = &store.sound[app.voice];
    memcpy(app.base, sd->patch, FP_SIZE);
    app.kit = sd->fx_on & KIT_FLAG;
    app.tone = sd->tone;
    app.attack = sd->attack;
    app.release = sd->release;
    for (f = 0; f < FX_N; f++)
        fx.on[f] = (sd->fx_on >> f) & 1u;
    memcpy(fx.p, sd->fx_p, sizeof fx.p);
    app.op_off = 0;
    app_env_keep();
    syn_cut();                            /* (the notes of the sound before end with it) */
    app_apply();
}

typedef struct { sound_t s; uint8_t voice, op_off; } kept_t;
static kept_t trk[SEQ_TRACKS];            /* the tracks' kept sounds (app_track) */
static kept_t cmp_mine;                   /* the sound in the hands while the one before it is heard (app.cmp) */
/* the sound in the hands, as it is now with every edit, into a kept one; and a kept one back into the hands */
static void kept_from_hands(kept_t *e)
{
    uint32_t f;
    if (app.cmp) {                        /* (the one before is only listened to) */
        *e = cmp_mine;
        return;
    }
    memcpy(e->s.patch, app.base, FP_SIZE);
    e->s.tone = app.tone;
    e->s.attack = app.attack;
    e->s.release = app.release;
    e->s.fx_on = app.kit;
    for (f = 0; f < FX_N; f++)
        e->s.fx_on |= (uint8_t)((fx.on[f] ? 1u : 0u) << f);
    memcpy(e->s.fx_p, fx.p, sizeof e->s.fx_p);
    e->s.used = 1;
    e->voice = app.voice;
    e->op_off = app.op_off;
}
static void kept_to_hands(const kept_t *e)
{
    uint32_t f;
    app.cmp = 0;
    memcpy(app.base, e->s.patch, FP_SIZE);
    app.kit = e->s.fx_on & KIT_FLAG;
    app.tone = e->s.tone;
    app.attack = e->s.attack;
    app.release = e->s.release;
    for (f = 0; f < FX_N; f++)
        fx.on[f] = (e->s.fx_on >> f) & 1u;
    memcpy(fx.p, e->s.fx_p, sizeof fx.p);
    app.voice = e->voice;
    app.op_off = e->op_off;
}
/* ... and heard from now on. Notes that sound go on, unless its operators are wired another way (syn_cut) */
static void kept_play(const kept_t *e)
{
    uint32_t alg = app.base[FP_ALG], kit = app.kit;
    kept_to_hands(e);
    app_env_keep();
    fx.tail = 0;
    if (app.base[FP_ALG] != alg || app.kit != kit)
        syn_cut();
    app_apply();
}

/* EDITS. A sound that was changed and not saved is not lost by going to another: PRESETS and ALGORITHM bring it back
 * as it was left, until it is switched off (the last EDITS_N of them). A sound picked over MIDI comes as it is stored */
#define EDITS_N 16u
static struct { kept_t k; uint32_t at; } edits[EDITS_N];   /* at: the higher, the later it was left; 0: free */
static uint32_t edits_at;
static kept_t undone;                     /* what SEL + HOME took back, to bring it back */
/* the sound in the hands is not as its place holds it */
static uint32_t hands_edited(void)
{
    const sound_t *sd = &store.sound[app.voice % NSLOTS];
    uint32_t f, on = app.kit;
    for (f = 0; f < FX_N; f++)
        on |= (uint32_t)(fx.on[f] & 1u) << f;
    return sd->used == 1u && (memcmp(sd->patch, app.base, FP_SIZE) || sd->tone != app.tone || sd->attack != app.attack ||
                              sd->release != app.release || sd->fx_on != on || memcmp(sd->fx_p, fx.p, sizeof fx.p));
}
/* ... or sounds otherwise: an operator is switched off (SAVE does not keep that) */
static uint32_t hands_other(void) { return app.op_off || hands_edited(); }
/* the hands hold a sound of another name than their place: one only heard, from a computer (app_sysex) */
static uint32_t hands_heard(void) { return memcmp(store.sound[app.voice % NSLOTS].patch + FP_NAME, app.base + FP_NAME, 10) != 0; }
static void edit_free(uint32_t voice)
{
    uint32_t i;
    for (i = 0; i < EDITS_N; i++)
        if (edits[i].at && edits[i].k.voice == voice)
            edits[i].at = 0;
}
static void edit_drop(uint32_t voice)     /* that place has another sound now */
{
    edit_free(voice);
    if (undone.voice == voice)
        undone.s.used = 0;
}
/* HOME, SEL held: the sound as its place holds it, to hear what the edits did; let go: with them */
static void cmp_start(void)
{
    kept_t was;
    kept_from_hands(&cmp_mine);
    memset(&was, 0, sizeof was);
    was.s = store.sound[app.voice % NSLOTS];
    was.voice = app.voice;
    kept_play(&was);
    app.cmp = 1;
    app_say("BEFORE", C_ORANGE);
}
static void cmp_let_go(void)
{
    if (!app.cmp)
        return;
    kept_play(&cmp_mine);
    app_say("AFTER", C_WHITE);
}
/* SEL + HOME: the edits away, for good; again: back */
static void cmp_undo(void)
{
    cmp_let_go();
    if (hands_other()) {
        cmp_start();
        app.cmp = 0;                      /* (it stays) */
        edit_free(app.voice);             /* (older ones, when it was picked over MIDI) */
        undone = cmp_mine;
        app_say("UNDONE", C_ORANGE);
    } else if (undone.s.used && undone.voice == app.voice) {
        kept_play(&undone);
        undone.s.used = 0;
        app_say("REDONE", C_WHITE);
    }
}
static void edit_leave(void)              /* the hands are about to take another sound */
{
    uint32_t i, to = 0;
    if (!app.fx_down_all)                 /* (ALL's goes on over the next sound) */
        fx_let_go();
    cmp_let_go();
    if (!hands_other() || hands_heard())
        return;
    for (i = 0; i < EDITS_N; i++) {
        if (edits[i].at && edits[i].k.voice == app.voice) {
            to = i;
            break;
        }
        if (edits[i].at < edits[to].at)
            to = i;
    }
    kept_from_hands(&edits[to].k);
    edits[to].at = ++edits_at;
}
static void app_pick(uint32_t voice)      /* the panel picks a sound: with the edits it was left with */
{
    uint32_t i;
    edit_leave();
    app_load(voice);
    for (i = 0; i < EDITS_N; i++)
        if (edits[i].at && edits[i].k.voice == app.voice) {
            kept_play(&edits[i].k);
            edits[i].at = 0;
        }
}
/* a track that was left sounds on with its kept sound: give it to the synth as the track's part */
static void trk_sound(uint32_t t)
{
    uint8_t p[FP_SIZE];
    sound_bake(p, trk[t].s.patch, trk[t].s.attack, trk[t].s.release, trk[t].op_off);
    p[FP_ALG] |= trk[t].s.fx_on & KIT_FLAG;
    syn_set_track(1u + t, p, trk[t].s.tone * 24);
    fx_set_track(1u + t, trk[t].s.fx_on, trk[t].s.fx_p);   /* and its own effects, as its sound has them */
}
/* The sequencer's tracks and their sounds. The picked track is the instrument in the hands: it sounds as the
 * keys do, so PRESETS and every page change it while it plays. Picking another track leaves this one with the
 * sound as it is now (kept here to come back to, and given to the synth as the track's part); a track come
 * back to brings its sound back into the hands. A track never left has none: it follows the keys. */
static void app_track(uint32_t to)
{
    uint32_t from = play.pattern, lk;
    if (to >= SEQ_TRACKS || to == from || from >= SEQ_TRACKS)
        return;
    fx_let_go();                          /* (an effect on only while SEL is held is not kept) */
    cmp_let_go();
    kept_from_hands(&trk[from]);          /* the one left: its sound, to edit again later ... */
    trk_sound(from);                      /* ... and as it sounds, for the track to play on with */
    lk = hal_lock();
    play.own |= (uint8_t)(1u << from);
    play.pattern = (uint8_t)to;
    hal_unlock(lk);
    if (trk[to].s.used) {                 /* the one picked had a sound: it is the keys' again */
        kept_to_hands(&trk[to]);
        app_env_keep();
        syn_cut();
        app_apply();
    }
}

#define SPLASH_MS 2200u

/* the loop, as it keeps itself (src/keep.c): the store's first bytes (the settings), the tracks' first steps, and all
 * that is after the sounds. So what is kept by SAVE and what keeps itself are the same thing, and read the same way */
typedef struct {
    uint8_t head[__builtin_offsetof(__typeof__(store), pat)];
    seq_pattern_t pat[SEQ_TRACKS];
    __typeof__(store.trk) trk;
} loop_t;
/* (packed, at the very worst every other byte a zero: half as much again) */
_Static_assert(sizeof(loop_t) * 3u / 2u + 2u + sizeof(keep_head_t) <= KEEP_SLOT, "any loop fits a slot");
static void loop_from_store(loop_t *l)
{
    memset(l, 0, sizeof *l);
    memcpy(l->head, &store, sizeof l->head);
    memcpy(l->pat, store.pat, sizeof l->pat);
    memcpy(&l->trk, &store.trk, sizeof l->trk);
}
static void loop_to_store(const loop_t *l)
{
    memcpy(&store, l->head, sizeof l->head);
    memcpy(store.pat, l->pat, sizeof l->pat);
    memcpy(&store.trk, &l->trk, sizeof l->trk);
}
/* the loop as it is now: the instrument's settings, the tracks and their sounds */
static void loop_now(loop_t *l)
{
    __typeof__(store.trk) *k = &l->trk;
    uint32_t t, magic = STORE_MAGIC;
    uint16_t tempo = play.tempo;
    memset(l, 0, sizeof *l);
    k->magic = TRK_MAGIC;
    k->picked = (uint8_t)(play.pattern | (play.free ? TRK_FREE : 0u));
    k->own = (uint8_t)(play.own & ~(1u << play.pattern % SEQ_TRACKS));   /* (the picked track's is the keys' sound) */
    for (t = 0; t < SEQ_TRACKS; t++) {
        memcpy(&k->t[t], &trk[t], sizeof trk[t]);
        k->len[t] = play.pat[t].len;
        k->rate[t] = (uint8_t)(play.trate[t] % 6u + 1u);
    }
    memcpy(k->more, play.more, sizeof k->more);
    /* the picked track's is the sound in the hands, with every edit: kept too, so that what was heard comes back */
    kept_from_hands((kept_t *)&k->t[play.pattern % SEQ_TRACKS]);
    k->spare[0] = 1;                      /* (the picked track's entry is the keys' sound as it was) */
    k->spare[1] = play.bars;
    memcpy(l->pat, play.pat, sizeof l->pat);
#define HEAD(f) l->head[__builtin_offsetof(__typeof__(store), f)]
    memcpy(&HEAD(magic), &magic, sizeof magic);
    memcpy(&HEAD(tempo), &tempo, sizeof tempo);
    HEAD(swing) = play.swing;
    HEAD(glide) = app.glide;
    HEAD(transpose) = (uint8_t)app.transpose;
    HEAD(arp_mode) = play.arp_mode;
    HEAD(arp_oct) = play.arp_oct;
    HEAD(arp_rate) = play.arp_rate;
    HEAD(arp_gate) = play.arp_gate;
    HEAD(seq_rate) = play.trate[play.pattern % SEQ_TRACKS];
    HEAD(seq_gate) = play.seq_gate;
    HEAD(voice) = app.voice;
#undef HEAD
}
static uint32_t loop_empty(const loop_t *l)   /* no track has a note */
{
    uint32_t t, i;
    for (t = 0; t < SEQ_TRACKS; t++) {
        for (i = 0; i < SEQ_STEPS; i++)
            if (step_n(&l->pat[t].step[i]))
                return 0;
        for (i = 0; i < SEQ_MORE && l->trk.magic == TRK_MAGIC; i++)
            if (step_n(&l->trk.more[t][i]))
                return 0;
    }
    return 1;
}

/* the instrument's settings and the patterns into the store (not yet written) */
static void store_settings(void)
{
    static loop_t l;
    loop_now(&l);
    memcpy(store.pat + SEQ_TRACKS, play.pat + SEQ_TRACKS, sizeof store.pat - sizeof l.pat);
    loop_to_store(&l);
}

/* The loop keeps itself, playing or not, once it has been left alone for LOOP_REST, or LOOP_LONGEST after its first
 * change while it goes on being changed. Looked at four times a second: is it what would come back after switching
 * off? That is the newest record, if it belongs to the store as it is, else the store. With no note in any track
 * there is no loop to keep (but one that was emptied is kept empty) */
#define LOOP_REST 2000u
#define LOOP_LONGEST 10000u
#define LOOP_LOAD 60u                     /* percent of its time the sound may need while a page is written */
#define LOOP_QUIET 1500u                  /* nothing heard and nothing touched for so long: time to erase what is done with */
static struct { uint32_t looked, hash, seen_hash, changed, first, begun, erased; uint8_t pending, failed, lost; } loop;
/* What the keys have learnt (touch.c: where each lower key's firm presses land) keeps itself, so the instrument knows
 * its keys and its player when it is switched on. It must not put at risk what SAVE keeps (a piece of the store is a
 * whole sector erased and written again: power lost in that moment takes the stored tracks with it), so it has a
 * sector of flash of its own (hal_keys_*): a record is one page, written into erased flash after the one before it,
 * and the newest one whose sum is right counts. Sixteen fit; then the sector is erased and it starts again (power
 * lost just then: the keys start as new ones, nothing else). The TOUCH setting is in it too (another one is
 * written without waiting for KEYS_EVERY, once). A page takes the sound 2 ms and an erase stops it for a
 * moment: only when nothing plays, nothing is held, nothing has been heard or touched for KEYS_QUIET, no loop is
 * being kept, no computer records and none has sent anything for as long (a backup, sounds: a write stops the cable
 * for a moment); when a key has moved by KEYS_BY steps (two counts each) from what the flash
 * has; KEYS_EVERY apart at least. */
#define KEYS_MAGIC 0x3259454Bu            /* "KEY2" */
#define KEYS1_MAGIC 0x3159454Bu           /* "KEY1": up to 1.4.0, without the setting */
#define KEYS_PAGES (KEYS_SIZE / 256u)
#define KEYS_QUIET 4000u
#define KEYS_EVERY 60000u
#define KEYS_BY 6u
typedef struct { uint32_t magic, seq; uint8_t firm[TOUCH_TOP0]; uint32_t crc; } keys1_rec_t;
typedef struct { uint32_t magic, seq; uint8_t firm[TOUCH_TOP0]; uint8_t feel, spare[3]; uint32_t crc; } keys_rec_t;
static struct {
    uint32_t seq, last, writes, erases;
    uint32_t cable;                       /* when a computer last sent something of ours: a backup or sounds may be under way */
    uint8_t have, page, dead;             /* a record was found; the next page to write (KEYS_PAGES: none is erased); the flash failed */
    uint8_t firm[TOUCH_TOP0], feel;       /* as the flash has them, and the setting */
    uint8_t tried;                        /* the setting last written, whether the flash took it or not */
    uint8_t buf[256] __attribute__((aligned(4)));
} keys;
static void keys_load(void)
{
    keys_rec_t r;
    keys1_rec_t r1;
    uint32_t p, i, used = 0, old = 0, sum = 0;
    memset(&keys, 0, sizeof keys);
    keys.cable = hal_ms() | 1u;
    for (p = 0; p < KEYS_PAGES; p++) {
        if (hal_keys_read(keys.buf, p * 256u, 256u)) {
            keys.dead = 1;
            return;
        }
        for (i = 0; i < 256u && keys.buf[i] == 0xFFu; i++)
            ;
        if (i == 256u)
            continue;
        used = p + 1u;                    /* (written after the last page with anything in it, whatever that is) */
        memcpy(&r, keys.buf, sizeof r);
        memcpy(&r1, keys.buf, sizeof r1);
        if (r.magic == KEYS1_MAGIC ? r1.crc != keep_crc(0, &r1, sizeof r1 - sizeof r1.crc) :
                                     r.magic != KEYS_MAGIC || r.crc != keep_crc(0, &r, sizeof r - sizeof r.crc) || r.feel >= TOUCH_FEELS)
            continue;
        if (keys.have && (int32_t)(r.seq - keys.seq) <= 0)
            continue;
        keys.have = 1;
        old = r.magic == KEYS1_MAGIC;
        keys.feel = old ? FEEL_MEDIUM : r.feel;
        keys.seq = r.seq;
        memcpy(keys.firm, r.firm, sizeof keys.firm);
    }
    keys.page = (uint8_t)used;
    /* one without the setting: keys that had learnt soft playing keep it, as LIGHT */
    for (i = 0; i < TOUCH_TOP0; i++)
        sum += TOUCH_FIRM_LO + 2u * keys.firm[i];
    touch_set_feel(!keys.have ? FEEL_MEDIUM : old && sum > (TOUCH_FIRM[FEEL_LIGHT] + TOUCH_FIRM[FEEL_MEDIUM]) / 2u * TOUCH_TOP0 ? FEEL_LIGHT : keys.feel);
    keys.feel = keys.tried = touch_feel;
    for (i = 0; i < TOUCH_TOP0; i++) {
        if (keys.have)
            touch_set(i, keys.firm[i]);
        else
            keys.firm[i] = (uint8_t)touch_get(i);
    }
}
static void keys_write(void);
static void keys_keep(void)
{
    uint32_t now = hal_ms(), k, moved = 0;
    if (keys.dead || play.playing || app.keys || keep.busy || hal_recorded() || app.reset_watch ||
        (int32_t)(now - app.loud_ms) <= (int32_t)KEYS_QUIET || (int32_t)(now - app.touched) <= (int32_t)KEYS_QUIET ||
        (int32_t)(now - keys.cable) <= (int32_t)KEYS_QUIET || (keys.last && now - keys.last < KEYS_EVERY && touch_feel == keys.tried))
        return;
    moved = touch_feel != keys.feel;
    for (k = 0; k < TOUCH_TOP0 && !moved; k++) {
        uint32_t a = touch_get(k), b = keys.firm[k];
        moved = (a > b ? a - b : b - a) >= KEYS_BY;
    }
    if (moved)
        keys_write();
}
/* SAVE: the TOUCH setting with it, at once: while a computer records keys_keep would wait for good */
static void keys_save(void)
{
    if (!keys.dead && touch_feel != keys.feel)
        keys_write();
}
static void keys_write(void)
{
    keys_rec_t r;
    uint32_t k;
    keys.last = hal_ms() | 1u;
    keys.tried = touch_feel;
    if (keys.page >= KEYS_PAGES) {        /* full, or something else lies there: erased, and from its start */
        keys.erases++;
        if (hal_keys_erase()) {
            keys.dead = 1;
            return;
        }
        keys.page = 0;
    }
    memset(&r, 0, sizeof r);
    r.magic = KEYS_MAGIC;
    r.feel = touch_feel;
    r.seq = keys.seq + 1u;
    for (k = 0; k < TOUCH_TOP0; k++)
        r.firm[k] = (uint8_t)touch_get(k);
    r.crc = keep_crc(0, &r, sizeof r - sizeof r.crc);
    memset(keys.buf, 0xFF, sizeof keys.buf);
    memcpy(keys.buf, &r, sizeof r);
    k = keys.page++;                      /* (the page is spent whether it took the record or not) */
    keys.writes++;
    if (hal_keys_prog(k * 256u, keys.buf) || hal_keys_read(keys.buf, k * 256u, sizeof r) || memcmp(keys.buf, &r, sizeof r))
        return;                           /* not taken: the next one in a while, on the next page */
    keys.seq = r.seq;
    keys.have = 1;
    memcpy(keys.firm, r.firm, sizeof keys.firm);
    keys.feel = r.feel;
}

/* a computer records, and somebody may be playing: for LOOP_REC_QUIET nothing heard, no key, nothing touched, nothing
 * from a computer or another instrument (loop_busy: a note, a sound picked, a message of ours), nothing changed in
 * what is to be kept, and the recording itself that old, says nobody is. (An instrument left alone for a minute, then
 * a sound picked from a computer, the recording started and a note: without the last four the pages went out just
 * before that note) */
#define LOOP_REC_QUIET 30000u
static uint32_t loop_busy_ms;
static void loop_busy(void) { loop_busy_ms = hal_ms(); }
static int loop_rec_wait(uint32_t now)
{
    static uint32_t since;
    static uint8_t was;
    uint32_t rec = (uint32_t)hal_recorded();
    if (rec && !was)
        since = now;
    was = (uint8_t)rec;
    return rec && (play.playing || app.keys || (int32_t)(now - app.loud_ms) <= (int32_t)LOOP_REC_QUIET ||
                   (int32_t)(now - app.touched) <= (int32_t)LOOP_REC_QUIET || (int32_t)(now - loop_busy_ms) <= (int32_t)LOOP_REC_QUIET ||
                   (loop.pending && now - loop.changed <= LOOP_REC_QUIET) || now - since <= LOOP_REC_QUIET);
}
static void loop_tick(void)
{
    static loop_t l;
    uint32_t now = hal_ms(), base, kept, empty, kept_empty, splash = (int32_t)(app.boot_until - now) > 0;
    (void)loop_rec_wait(now);             /* (it notes when a recording begins: asked every time) */
    if (app.reset_watch)                  /* (SAVE held while switching on: what is there is about to go) */
        return;
    if (keep.busy) {
        int rc;
        /* a page stops the cable too, for a packet or two, and the computer then has too little sound for the next
         * tenth of a second: it fills up with silence, in whatever sounds by then (measured 2026-12-19: a note that
         * began right after a page written in a rest had nine gaps in it). So while a computer records, only once
         * it stops, or when nobody is playing (loop_rec_wait) */
        if (loop_rec_wait(now)) {
            loop.begun = now | 1u;        /* (the wait for a better moment, below, starts when this one is over) */
            return;
        }
        /* a page takes the sound up to 2 of a block's 2.9 ms: while the sound itself needs much of it, a later
         * moment is better; but not for ever */
        if ((hal_load() & 255u) > LOOP_LOAD && now - loop.begun < LOOP_LONGEST)
            return;
        rc = keep_step();
        if (rc)
            loop.failed = rc < 0;
        return;
    }
    /* (while the start-up screen shows, all that is done with; later only when room gets short: the lights blink) */
    if (now - loop.erased >= 100u && !play.playing && !app.keys && !loop_rec_wait(now) &&
        (splash ? (int32_t)(now - app.loud_ms) > 50 :   /* (signed: the sound's interrupt may say it later than now was read) */
         keep_free() <= 4u && (int32_t)(now - app.loud_ms) > (int32_t)LOOP_QUIET && (int32_t)(now - app.touched) > (int32_t)LOOP_QUIET)) {
        loop.erased = now;
        if (keep_erase())
            return;
    }
    if (now - loop.looked < 250u)
        return;
    loop.looked = now;
    if (loop.lost) {                      /* (a SAVE the flash did not take: what it holds is not known; SAVE breathes) */
        loop.pending = loop.failed = 1;
        return;
    }
    loop_from_store(&l);
    base = keep_crc(0, &l, sizeof l);
    kept = base;
    kept_empty = loop_empty(&l);
    if (keep.have && keep.head.base == base) {
        kept = keep.head.hash;
        kept_empty = keep.head.empty;
    }
    loop_now(&l);
    loop.hash = keep_crc(0, &l, sizeof l);
    empty = loop_empty(&l);
    if (loop.hash == kept || (empty && kept_empty)) {
        loop.pending = 0;
        return;
    }
    if (!loop.pending) {
        loop.pending = 1;
        loop.first = now;
        loop.seen_hash = ~loop.hash;
    }
    if (loop.seen_hash != loop.hash) {
        loop.seen_hash = loop.hash;
        loop.changed = now;
    }
    if (now - loop.changed < LOOP_REST && now - loop.first < LOOP_LONGEST)
        return;
    /* (a loop that never stops leaves no moment to erase in: with little room left, less often) */
    if (now - loop.begun < (keep_free() > 2u ? LOOP_REST : 60000u) && loop.begun)
        return;
    if (keep_begin(&l, sizeof l, loop.hash, base, empty)) {
        loop.begun = now | 1u;
        loop.first = now;
    }
}

/* after each write of the store (ok: it went in). The store may be what it was once before (a second factory reset,
 * say), and a record from then would count again: then the store's loop becomes the newest record, at once. The
 * sound has just stopped for the store, so there may be an erase too. Returns ok */
static int loop_saved(int ok)
{
    static loop_t l;
    uint32_t base;
    loop.lost = !ok;
    if (!ok)
        return 0;
    loop.failed = 0;
    while (keep.busy)
        keep_step();
    loop_from_store(&l);
    base = keep_crc(0, &l, sizeof l);
    if (keep.have && keep.head.base == base && keep.head.hash != base) {
        while (!keep_begin(&l, sizeof l, base, base, loop_empty(&l)) && keep_erase())
            ;
        while (keep.busy)
            keep_step();
    }
    return 1;
}

/* A piece of the store into the flash (from, n: where it lies in the store). Only once the whole store is in
 * the flash can a piece go there alone: a new instrument has nothing there yet, and a piece written by itself
 * would leave the rest as the erased flash is, to be read back as sounds at the next start. So the first write
 * is always all of it. */
static uint8_t store_whole;               /* the flash holds the whole store (read from it at the start, or written since) */
static int store_put(uint32_t from, uint32_t n)
{
    int rc;
    if (store_whole)
        return hal_store_write(&store, sizeof store, from, n);
    if (store.magic != STORE_MAGIC)       /* (never stored: with the settings as they are, and marked as a store) */
        store_settings();
    rc = hal_store_write(&store, sizeof store, 0, sizeof store);
    if (!rc)
        store_whole = 1;
    return rc;
}

/* All of it after sounds have moved from the instruments' places to yours (store_renew, store_rebank): yours first, whole
 * sectors, then what lies before them and not those again. With the power gone in between, a moved sound is where it
 * was, where it went, or both; from the front it could be in neither */
static int store_put_moved(void)
{
    uint32_t at = (uint32_t)((uint8_t *)&store.sound[STOCK_VOICES] - (uint8_t *)&store) / 4096u * 4096u;
    int rc = hal_store_write(&store, sizeof store, at, sizeof store - at);
    return rc ? rc : hal_store_write(&store, sizeof store, 0, at);
}

/* SAVE: the sound, with its effects, into place dst (the place it is in); the
 * settings and the patterns with it. Only the pieces of the store those lie in are written */
static int place_is_first(uint32_t k);
/* a copy of one of the instruments gets a number after its name, the first that no sound has: "SOFT PLU 2" (ten
 * characters: the name makes room). It keeps the instrument's look (look_of) */
static void name_copy(uint8_t *name)
{
    uint8_t to[10];
    uint32_t n, i, len = 10, k;
    while (len && name[len - 1u] == ' ')
        len--;
    for (n = 2; n < 100u; n++) {
        memset(to, ' ', sizeof to);
        i = len < 8u ? len : 8u;
        memcpy(to, name, i);
        while (i && to[i - 1u] == ' ')
            i--;
        i += n < 10u || i < 8u;           /* (from 10 on a long name has no room for the space: "SOFT PLU10") */
        if (n >= 10u)
            to[i++] = (uint8_t)('0' + n / 10u);
        to[i] = (uint8_t)('0' + n % 10u);
        for (k = 0; k < NSLOTS && !(store.sound[k].used && !memcmp(store.sound[k].patch + FP_NAME, to, 10)); k++)
            ;
        if (k == NSLOTS)
            break;
    }
    if (n < 100u)
        memcpy(name, to, 10);
}
static void app_save(uint32_t dst)
{
    sound_t *sd;
    uint32_t f;
    if (dst >= NSLOTS)
        return;
    /* A built-in instrument is a starting point, not the user's storage. Keep it as it came and
     * make the first edit a user sound; later saves then replace that copy in place. */
    if (place_is_first(dst)) {
        for (dst = STOCK_VOICES; dst < NSLOTS && store.sound[dst].used; dst++)
            ;
        if (dst == NSLOTS) {
            app_say("NO SPACE", C_RED);
            return;
        }
        if (!hands_heard())               /* (a sound that was heard from a computer has a name of its own) */
            name_copy(app.base + FP_NAME);
    }
    edit_drop(app.voice);
    edit_drop(dst);
    sd = &store.sound[dst];
    memcpy(sd->patch, app.base, FP_SIZE);
    sd->tone = app.tone;
    sd->attack = app.attack;
    sd->release = app.release;
    sd->fx_on = app.kit;
    for (f = 0; f < FX_N; f++)
        sd->fx_on |= (uint8_t)((fx.on[f] & 1u) << f);
    memcpy(sd->fx_p, fx.p, sizeof fx.p);
    sd->used = 1;
    app.voice = (uint8_t)dst;
    store_settings();
    if (loop_saved(!store_put(0, (uint32_t)((uint8_t *)store.sound - (uint8_t *)&store)) &&
                   !store_put((uint32_t)((uint8_t *)sd - (uint8_t *)&store), sizeof *sd) &&
                   !store_put((uint32_t)((uint8_t *)&store.trk - (uint8_t *)&store), sizeof store.trk))) {
        app.saved_until = hal_ms() + 1000u;
        app_say("SAVED", C_GREEN);
    } else {
        app_say("NOT SAVED", C_RED);      /* (the flash did not take it) */
    }
}

/* a place as it is at first: one of the instruments' holds its sound, any other none */
static void place_first(uint32_t k)
{
    sound_t *sd = &store.sound[k];
    memset(sd, 0, sizeof *sd);
    if (k >= INSTR_N)
        return;
    syn_unpack(sd->patch, INSTR_VMEM[k]);
    sd->fx_on = INSTR_FX[k].on | (k >= KIT_FIRST ? KIT_FLAG : 0u);
    memcpy(sd->fx_p, INSTR_FX[k].p, sizeof sd->fx_p);
    sd->used = 1;
}
/* the instruments; none of yours, no patterns */
static void store_factory(void)
{
    uint32_t i;
    memset(&store, 0, sizeof store);
    fx_init();
    for (i = 0; i < INSTR_N; i++)
        place_first(i);
}

/* Place k holds a sound of M-VAVE's bank, as it came. (Up to 1.3 the first 128 places were that bank.) */
static int place_is_stock(uint32_t k)
{
    uint8_t p[FP_SIZE];
    const sound_t *sd = &store.sound[k];
    syn_unpack(p, STOCK_VMEM[k]);
    return !memcmp(p, sd->patch, FP_SIZE) && !sd->tone && !sd->attack && !sd->release && !sd->fx_on;
}
/* ... or one of ours, as it came */
static int place_is_first(uint32_t k)
{
    uint8_t p[FP_SIZE];
    if (k >= KIT_FIRST && k < INSTR_N)
        return (store.sound[k].fx_on & KIT_FLAG) && !memcmp(drum[(k - KIT_FIRST) * KIT_N], store.sound[k].patch, FP_SIZE);
    if (k >= INSTR_N)
        return 0;
    syn_unpack(p, INSTR_VMEM[k]);
    return !memcmp(p, store.sound[k].patch, FP_SIZE);
}
/* A store from then: the instruments take its first places. Nothing of yours goes: a sound of the bank that was
 * changed, or that a track or the keys play, moves to your next empty place (none there: any empty one; none at all:
 * it stays, and that instrument is missing). Returns 0: it is not from then. In the first 128 places such a store has
 * every one in use, one of ours hardly any after the instruments */
static int store_renew(void)
{
    uint32_t i, t, k, n = 0;
    for (i = KIT_FIRST; i < STOCK_VOICES; i++)
        n += store.sound[i].used == 1u && !place_is_first(i);
    if (n <= (STOCK_VOICES - KIT_FIRST) / 2u)
        return 0;
    for (i = 0; i < STOCK_VOICES; i++) {
        uint32_t wanted = i == store.voice;
        for (t = 0; t < SEQ_TRACKS && store.trk.magic == TRK_MAGIC; t++)
            wanted |= store.trk.t[t].s.used == 1u && store.trk.t[t].voice == i;
        if (!wanted && place_is_stock(i))
            store.sound[i].used = 0;
    }
    for (i = 0; i < STOCK_VOICES; i++) {
        if (!store.sound[i].used || place_is_first(i))
            continue;
        for (k = STOCK_VOICES; k < NSLOTS && store.sound[k].used; k++)
            ;
        if (k == NSLOTS && i < INSTR_N)
            for (k = INSTR_N; k < STOCK_VOICES && store.sound[k].used; k++)
                ;
        if (k == NSLOTS || store.sound[k].used)
            continue;
        store.sound[k] = store.sound[i];
        store.sound[i].used = 0;
        if (store.voice == i)
            app.voice = (uint8_t)k;       /* (for app_init: what is in the hands went there) */
    }
    for (i = 0; i < STOCK_VOICES; i++)
        if (!store.sound[i].used)
            place_first(i);
    return 1;
}
#ifdef WAS_N
/* s is what row w of WAS says: a sound the bank had in that place up to 1.5.1, as it came */
static int sound_was(const sound_t *s, uint32_t w)
{
    uint8_t p[FP_SIZE];
    if (s->used != 1u || s->tone || s->attack || s->release || s->fx_on != (WAS[w].on | (WAS[w].at >= KIT_FIRST ? KIT_FLAG : 0u)) ||
        memcmp(s->fx_p, WAS[w].p, sizeof s->fx_p))
        return 0;
    syn_unpack(p, WAS[w].vmem);
    return !memcmp(p, s->patch, FP_SIZE);
}
/* A store with such sounds in it: each that is as it came makes room for the one that is there now; one that was
 * changed stays. A loop's track keeps the sound it was made with, but for a kit: of a kit only the kick is kept with a
 * track, the other drums are the firmware's, so it gets the kit that is in its place now, all of it.
 * Returns 0: none was there */
static int store_retire(void)
{
    uint32_t w, t, any = 0;
    for (w = 0; w < WAS_N; w++) {
        uint32_t at = WAS[w].at;
        if (sound_was(&store.sound[at], w)) {
            place_first(at);
            any = 1;
        }
        for (t = 0; at >= KIT_FIRST && store.trk.magic == TRK_MAGIC && t < SEQ_TRACKS; t++)
            if (place_is_first(at) && sound_was(&store.trk.t[t].s, w)) {
                store.trk.t[t].s = store.sound[at];
                any = 1;
            }
    }
    return (int)any;
}
#endif
#ifdef PREV_N
/* Place k holds the sound the bank before had there, as it came */
static int place_is_prev(uint32_t k)
{
    uint8_t p[FP_SIZE];
    const sound_t *sd = &store.sound[k];
    if (k >= PREV_N)
        return 0;
    syn_unpack(p, PREV_VMEM[k]);
    return !memcmp(p, sd->patch, FP_SIZE) && !sd->tone && !sd->attack && !sd->release && sd->fx_on == PREV_FX[k].on &&
           !memcmp(sd->fx_p, PREV_FX[k].p, sizeof sd->fx_p);
}
/* A store with the bank before in it (a quarter of its places still as they came is enough to know it): the
 * instruments' places get this bank. A sound of the old bank that was changed moves to your next empty place
 * (none there: it stays, and that instrument is missing its sound). Returns 0: it is not such a store */
static int store_rebank(void)
{
    uint32_t i, k, n = 0;
    for (i = 0; i < PREV_N; i++)
        n += store.sound[i].used == 1u && !place_is_first(i) && place_is_prev(i);
    if (n <= PREV_N / 4u)
        return 0;
    for (i = 0; i < KIT_FIRST; i++) {
        if (store.sound[i].used == 1u && place_is_first(i))
            continue;
        if (store.sound[i].used == 1u && !place_is_prev(i)) {
            for (k = STOCK_VOICES; k < NSLOTS && store.sound[k].used; k++)
                ;
            if (k == NSLOTS)
                continue;
            store.sound[k] = store.sound[i];
            if (store.voice == i)
                app.voice = (uint8_t)k;   /* (for app_init: what is in the hands went there) */
        }
        place_first(i);
    }
    return 1;
}
#endif
/* where a kept sound is from: its place v, if what is there has its name; else the place that has (the sound moved):
 * the one with the very same sound before one that only has the name */
static uint8_t place_named(uint32_t v, const sound_t *s)
{
    const uint8_t *patch = s->patch;
    uint32_t i;
    for (i = 0; i <= NSLOTS; i++) {
        uint32_t k = i ? i - 1u : v;
        if (store.sound[k].used == 1u && !memcmp(&store.sound[k], s, sizeof *s))
            return (uint8_t)k;
    }
    for (i = 0; i <= NSLOTS; i++) {
        uint32_t k = i ? i - 1u : v;
        if (store.sound[k].used == 1u && !memcmp(store.sound[k].patch + FP_NAME, patch + FP_NAME, 10))
            return (uint8_t)k;
    }
    return (uint8_t)v;
}

/* what the layout before left: every sound that is not the factory's any more goes to a place of yours, in
 * the order found; the patterns and the settings as they are. Returns 0 when carried over (and written) */
#define OLD_AT(field) ((uint32_t)((const uint8_t *)&((const store1_t *)0)->field - (const uint8_t *)0))
static int store_migrate(void)
{
    sound1_t old;
    tail1_t tail;
    uint32_t i, next = STOCK_VOICES, from = 0;
    if (hal_store_read(&tail, OLD_AT(tail), sizeof tail))
        return -1;
    memset(&store, 0, sizeof store);
    fx_init();
    for (i = 0; i < STOCK_VOICES; i++) {  /* (the bank as it was then; store_renew puts the instruments there) */
        syn_unpack(store.sound[i].patch, STOCK_VMEM[i]);
        memcpy(store.sound[i].fx_p, fx.p, sizeof fx.p);
        store.sound[i].used = 1;
    }
    for (i = 0; i < STOCK_VOICES && next < NSLOTS; i++) {
        if (hal_store_read(&old, OLD_AT(sound) + i * (uint32_t)sizeof old, sizeof old))
            return -1;
        syn_tidy(old.patch);              /* (as every sound is now, the factory's too) */
        if (!memcmp(&old, &store.sound[i], sizeof old))
            continue;                     /* the factory's still */
        memcpy(&store.sound[next], &old, sizeof old);
        store.sound[next].used = 1;
        if (i == tail.voice)
            from = next;                  /* (where it was switched off) */
        next++;
    }
    if (hal_store_read(store.pat, OLD_AT(pat), sizeof store.pat))
        return -1;
    store.tempo = tail.tempo;
    store.swing = tail.swing;
    store.glide = tail.glide;
    store.transpose = tail.transpose;
    store.arp_mode = tail.arp_mode;
    store.arp_oct = tail.arp_oct;
    store.arp_rate = tail.arp_rate;
    store.arp_gate = tail.arp_gate;
    store.seq_rate = tail.seq_rate;
    store.seq_gate = tail.seq_gate;
    store.voice = (uint8_t)(from ? from : tail.voice % STOCK_VOICES);
    store.magic = STORE_MAGIC;
    return store_put(0, sizeof store);
}

/* the number a sound goes by on the screen: its instrument's (1..20), or your place's (129..) */
static int32_t voice_number(void) { return app.voice < INSTR_N ? (int32_t)(app.voice / INSTR_VER) + 1 : (int32_t)app.voice + 1; }
/* PRESETS a click on: the instruments, each in the version it was last in, then the places of yours in use */
static uint32_t preset_step(int up)
{
    uint32_t v = app.voice, n;
    if (v < INSTR_N)
        v = v / INSTR_VER * INSTR_VER + (up ? INSTR_VER - 1u : 0u);
    for (n = 0; n < NSLOTS; n++) {
        v = (v + (up ? 1u : NSLOTS - 1u)) % NSLOTS;
        if (v < INSTR_N && store.sound[v / INSTR_VER * INSTR_VER + app.ver[v / INSTR_VER]].used)
            return v / INSTR_VER * INSTR_VER + app.ver[v / INSTR_VER];
        if (store.sound[v].used)
            return v;
    }
    return app.voice;
}
/* the sound just picked, to the computer: bank select and program change, as they come in (app_midi) */
static void voice_out(void)
{
    hal_midi_out(0xB0u, 0, app.voice >> 7);
    hal_midi_out(0xB0u, 32, 0);
    hal_midi_out(0xC0u, app.voice & 127u, 0);
}

/* the operators' orbits (draw_sound): how wide, the tilt; the middle's height; how far all have gone round; which one draws the line */
static struct { int32_t a[6], b[6], cy; uint32_t tilt, t, turn; uint8_t first[6], home; } orb;
#define ORBIT_PUSH 0x05000000             /* a click of ALGORITHM: 7 degrees in the first frame */
/* a new sound: its operators open out from the middle, coming round from that side */
static void orbits_enter(int32_t side)
{
    orb.turn = (uint32_t)(side * 0x2AAAAAAA);
    app.swing = app.push = 0;
}

/* A channel message over USB-MIDI, any channel: notes with their velocity; program change picks a sound, place
 * bank * 128 + program + 1, the bank from bank select (CC 0 and CC 32 added: 0 the places 1..128, 1 the places
 * 129..256, kept until the next one). An empty place, a bank there is none of, SAVE held: the sound stays.
 * PRESETS sends the same three messages out, channel 1; a program change that came in is not sent back. */
static void app_midi(uint32_t status, uint32_t d1, uint32_t d2)
{
    uint32_t st = status & 0xF0u, v;
    d1 &= 127u;
    d2 &= 127u;
    if (status < 0xF8u)                   /* (not the clock: that never stops) */
        loop_busy();
    if (st == 0x90u) {
        syn_note_in(d1, d2);
        if (!d2)                          /* (a note ended that way: its pressure is over too) */
            syn.press[d1] = 0;
    } else if (st == 0x80u) {
        syn_note_in(d1, 0);
        syn.press[d1] = 0;
    } else if (st == 0xA0u)               /* aftertouch: that note's pressure; channel pressure: all of them */
        syn.press[d1] = (uint8_t)d2;
    else if (st == 0xD0u)
        syn.press_all = (uint8_t)d1;
    else if (st == 0xB0u && d1 == 0u)
        app.bank_hi = (uint8_t)d2;
    else if (st == 0xB0u && d1 == 32u)
        app.bank_lo = (uint8_t)d2;
    else if (st == 0xC0u) {
        v = ((uint32_t)app.bank_hi + app.bank_lo) * 128u + d1;   /* (a DAW sends both, one of them 0) */
        if (v >= NSLOTS || v == app.voice || !store.sound[v].used)
            return;
        if (!app.still) {                 /* it arrives as with PRESETS, from the side its number lies on */
            app.pre_t0 = hal_ms() | 1u;
            orbits_enter(v > app.voice ? -1 : 1);
        }
        edit_leave();
        app_load(v);
    }
}

/* Sounds from a computer (tools/orrery_load.py) come as SysEx under the id anybody may use. Between F0 and F7:
 *   7D 'o' 'r' 'b' cmd ...
 *   00                  a load begins (what was waiting is dropped)
 *   01 v[128] cs        hear it: the voice (a DX7's packed 128 bytes) is the sound being played; SAVE keeps it
 *   02 ih il ph pl v cs wait for the end: voice number ih << 7 | il of this load (0, 1, 2 .. in order; one that
 *                       is there already is not taken twice), for place ph << 7 | pl (0..255), or 7F 7F:
 *                       your next empty place
 *   03 n                the end: n voices were sent (128: 0). All there and room for them: into their places,
 *                       stored, and the first of them plays. Else nothing changes and the screen says so
 *   07 ..as 02.. x[22] xs  the same with the sound's own settings after the voice: TONE, ATTACK, RELEASE (each
 *                       + 64), the effects that are on (bit f: effect f), every effect's three values; xs: their
 *                       check, as cs
 *   05 ph pl            that place as it was at first: one of the instruments' (1..100) its sound, any other empty
 *   06                  nothing: only the answer
 *   09 i                what is pattern i (0..15), or with i = 7F the instrument's settings? Answered with
 *                         7D 'o' 'r' 'b' 7D i d[..] cs    a pattern: its 16 steps (notes n, silenced, four notes)
 *                         and its length, 97 bytes; the settings: TEMPO (two sevens), SWING, GLIDE, TRANSP + 64,
 *                         the arpeggiator's MODE OCT RATE GATE, the sequencer's RATE GATE, 11 bytes
 *   0A i d[..] cs       that pattern, or those settings, from now on (what is out of range is brought in)
 *   0B                  the patterns and settings as they are now: stored
 *   08 ph pl            what is in that place? Answered with the sound itself, for a backup:
 *                         7D 'o' 'r' 'b' 7E ph pl used [v[128] cs x[22] xs]   (the part in brackets: a place in use;
 *                         v and x as 07 takes them, so what comes back can be sent again as it is)
 * cs: with the voice's bytes it sums to 0 in seven bits, as a DX7's does.
 * Every message is answered, so the computer can wait for each and send it again if nothing came:
 *   7D 'o' 'r' 'b' 7F cmd ok nh nl ah al bh bl
 * ok: 1 done, 0 not (2 at the end: no room). n: voices waiting (after 03: voices loaded; after 06: places of
 * yours in use). a, b: after 03 the first and the last place they went to; after 06, a: the place playing. */
#define IMP_MAX 128u
#define IMP_NEXT 0xFFFFu
static struct {
    uint16_t n;                           /* voices waiting */
    uint16_t dst[IMP_MAX];
    uint8_t v[IMP_MAX][128];
    uint8_t has_x[IMP_MAX], x[IMP_MAX][22];   /* (07: the sound's settings) */
} imp;

static void imp_say(uint32_t msg)
{
    app.imp_msg = (uint8_t)msg;
    app.imp_until = hal_ms() + 3000u;
}
static void imp_answer(uint32_t cmd, uint32_t ok, uint32_t n, uint32_t a, uint32_t b)
{
    uint8_t r[13];
    r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7F;
    r[5] = (uint8_t)cmd; r[6] = (uint8_t)ok;
    r[7] = (uint8_t)(n >> 7); r[8] = (uint8_t)(n & 127u);
    r[9] = (uint8_t)(a >> 7); r[10] = (uint8_t)(a & 127u);
    r[11] = (uint8_t)(b >> 7); r[12] = (uint8_t)(b & 127u);
    hal_sysex_out(r, sizeof r);
}
#define TRK_BLOB (4u + 128u + 22u)         /* a track's kept sound in a message (09 / 0A, 0x40 + track) */
#define MORE_BLOB (24u * (uint32_t)sizeof(seq_step_t))   /* a fifth of a track's later steps (09 / 0A, 0x50 + 4 x piece + track) */
static void sound_x(uint8_t *x, const sound_t *sd)
{
    uint32_t f, j;
    x[0] = (uint8_t)(sd->tone + 64);
    x[1] = (uint8_t)(sd->attack + 64);
    x[2] = (uint8_t)(sd->release + 64);
    x[3] = sd->fx_on & (((1u << FX_N) - 1u) | KIT_FLAG);
    for (f = 0; f < FX_N; f++)
        for (j = 0; j < 3u; j++)
            x[4u + f * 3u + j] = sd->fx_p[f][j] & 127u;
}
static void x_sound(sound_t *sd, const uint8_t *x)
{
    uint32_t f, j;
    sd->tone = (int8_t)clampi((int32_t)x[0] - 64, VALUES[V_TONE].lo, VALUES[V_TONE].hi);
    sd->attack = (int8_t)clampi((int32_t)x[1] - 64, VALUES[V_ATTACK].lo, VALUES[V_ATTACK].hi);
    sd->release = (int8_t)clampi((int32_t)x[2] - 64, VALUES[V_RELEASE].lo, VALUES[V_RELEASE].hi);
    sd->fx_on = x[3] & (((1u << FX_N) - 1u) | KIT_FLAG);
    for (f = 0; f < FX_N; f++)
        for (j = 0; j < 3u; j++)
            sd->fx_p[f][j] = (uint8_t)clampi(x[4u + f * 3u + j], 0, !j && (f == FX_FILTER || f == FX_REVERB) ? 2 : 100);
}
static int imp_voice_ok(const uint8_t *v)   /* 128 bytes and their check */
{
    uint32_t i, s = 0;
    for (i = 0; i < 129u; i++)
        s += v[i];
    return !(s & 127u);
}
static int imp_x_ok(const uint8_t *x)       /* 22 bytes and their check */
{
    uint32_t i, s = 0;
    for (i = 0; i < 23u; i++)
        s += x[i];
    return !(s & 127u);
}
static uint32_t imp_end(uint32_t n)       /* 1 loaded, 0 failed, 2 no room */
{
    uint32_t i, k, room = 0, need = 0, first = NSLOTS;
    if (!n || imp.n != n) {
        imp.n = 0;
        imp_say(1);                       /* something was lost on the way: nothing changes */
        return 0;
    }
    for (i = STOCK_VOICES; i < NSLOTS; i++)
        room += !store.sound[i].used;
    for (i = 0; i < n; i++)
        need += imp.dst[i] == IMP_NEXT;
    if (need > room) {
        imp.n = 0;
        imp_say(2);
        return 2;
    }
    app.imp_lo = 255;
    app.imp_hi = 0;
    edit_leave();                         /* (the first of them comes into the hands) */
    for (i = 0; i < n; i++) {
        sound_t *sd;
        k = imp.dst[i];
        if (k == IMP_NEXT)
            for (k = STOCK_VOICES; store.sound[k].used; k++)
                ;
        sd = &store.sound[k];
        memset(sd, 0, sizeof *sd);
        syn_unpack(sd->patch, imp.v[i]);
        syn_tidy(sd->patch);
        memcpy(sd->fx_p, FX_USUAL, sizeof sd->fx_p);
        if (imp.has_x[i]) {
            const uint8_t *x = imp.x[i];
            uint32_t f, j;
            sd->tone = (int8_t)clampi((int32_t)x[0] - 64, VALUES[V_TONE].lo, VALUES[V_TONE].hi);
            sd->attack = (int8_t)clampi((int32_t)x[1] - 64, VALUES[V_ATTACK].lo, VALUES[V_ATTACK].hi);
            sd->release = (int8_t)clampi((int32_t)x[2] - 64, VALUES[V_RELEASE].lo, VALUES[V_RELEASE].hi);
            sd->fx_on = x[3] & (((1u << FX_N) - 1u) | KIT_FLAG);
            for (f = 0; f < FX_N; f++)
                for (j = 0; j < 3u; j++)
                    sd->fx_p[f][j] = (uint8_t)clampi(x[4u + f * 3u + j], 0,
                                                     !j && (f == FX_FILTER || f == FX_REVERB) ? 2 : 100);
        }
        sd->used = 1;
        edit_drop(k);
        if (first == NSLOTS)
            first = k;
        if (k < app.imp_lo)
            app.imp_lo = (uint8_t)k;
        if (k > app.imp_hi)
            app.imp_hi = (uint8_t)k;
    }
    imp.n = 0;
    app.imp_n = (uint8_t)n;
    app_load(first);
    store.voice = app.voice;
    if (!loop_saved(!store_put(0, sizeof store))) {
        imp_say(1);
        return 0;
    }
    imp_say(0);
    return 1;
}
static void app_sysex(const uint8_t *p, uint32_t n)
{
    uint32_t k, i, ok = 0;
    if (n < 5u || p[0] != 0x7Du || p[1] != 'o' || p[2] != 'r' || p[3] != 'b')
        return;
    keys.cable = hal_ms() | 1u;
    loop_busy();
    switch (p[4]) {
    case 0:
        imp.n = 0;
        imp_answer(0, 1, 0, 0, 0);
        break;
    case 1:
        if (n == 5u + 129u && imp_voice_ok(p + 5)) {
            edit_leave();
            app.kit = 0;
            syn_unpack(app.base, p + 5);
            syn_tidy(app.base);
            app.tone = app.attack = app.release = 0;
            app.op_off = 0;
            app_env_keep();
            syn_cut();
            app_apply();
            imp_say(3);
            ok = 1;
        }
        imp_answer(1, ok, imp.n, 0, 0);
        break;
    case 2:
    case 7:
        if ((p[4] == 2u && n == 9u + 129u && imp_voice_ok(p + 9)) ||
            (p[4] == 7u && n == 9u + 129u + 23u && imp_voice_ok(p + 9) && imp_x_ok(p + 9 + 129))) {
            i = (uint32_t)p[5] << 7 | p[6];
            k = (uint32_t)p[7] << 7 | p[8];
            if (k == 0x3FFFu)
                k = IMP_NEXT;
            if (i < imp.n)
                ok = 1;                   /* (sent again: it is there) */
            else if (i == imp.n && imp.n < IMP_MAX && (k == IMP_NEXT || k < NSLOTS)) {
                imp.dst[imp.n] = (uint16_t)k;
                memcpy(imp.v[imp.n], p + 9, 128);
                imp.has_x[imp.n] = p[4] == 7u;
                if (p[4] == 7u)
                    memcpy(imp.x[imp.n], p + 9 + 129, 22);
                imp.n++;
                ok = 1;
            }
        }
        imp_answer(p[4], ok, imp.n, 0, 0);
        break;
    case 3:
        if (n == 6u) {
            ok = imp_end(p[5] ? p[5] : 128u);
            imp_answer(3, ok, ok == 1u ? app.imp_n ? app.imp_n : 128u : 0, app.imp_lo, app.imp_hi);
        }
        break;
    case 5:
        if (n == 7u) {
            k = (uint32_t)p[5] << 7 | p[6];
            if (k < NSLOTS) {
                ok = 1;
                edit_drop(k);
                if (k < INSTR_N) {        /* one of the instruments: as it came */
                    sound_t *sd = &store.sound[k];
                    place_first(k);
                    if (app.voice == k)
                        app_load(k);
                    ok = !store_put((uint32_t)((uint8_t *)sd - (uint8_t *)&store), sizeof *sd);
                } else if (store.sound[k].used) {
                    store.sound[k].used = 0;
                    if (app.voice == k)
                        app_load(0);
                    ok = !store_put((uint32_t)((uint8_t *)&store.sound[k] - (uint8_t *)&store), sizeof store.sound[k]);
                }
            }
        }
        imp_answer(5, ok, imp.n, 0, 0);
        break;
    case 8:
        if (n == 7u && ((uint32_t)p[5] << 7 | p[6]) < NSLOTS) {
            static uint8_t r[8 + 129 + 23];
            const sound_t *sd = &store.sound[(uint32_t)p[5] << 7 | p[6]];
            uint32_t f, j, s = 0, len = 8;
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7E;
            r[5] = p[5]; r[6] = p[6];
            r[7] = sd->used;
            if (sd->used) {
                uint8_t *v = r + 8, *x = r + 8 + 129;
                syn_pack(v, sd->patch);
                for (i = 0; i < 128u; i++)
                    s += v[i];
                v[128] = (uint8_t)((0u - s) & 127u);
                x[0] = (uint8_t)(sd->tone + 64);
                x[1] = (uint8_t)(sd->attack + 64);
                x[2] = (uint8_t)(sd->release + 64);
                x[3] = sd->fx_on & (((1u << FX_N) - 1u) | KIT_FLAG);
                for (f = 0; f < FX_N; f++)
                    for (j = 0; j < 3u; j++)
                        x[4u + f * 3u + j] = sd->fx_p[f][j] & 127u;
                for (i = 0, s = 0; i < 22u; i++)
                    s += x[i];
                x[22] = (uint8_t)((0u - s) & 127u);
                len = sizeof r;
            }
            hal_sysex_out(r, len);
        }
        break;
    case 9:
        if (n == 6u && p[5] == 0x71u) {   /* the loop keeping itself: pages written, the longest (us), late blocks, erases, records, free slots */
            uint8_t r[6 + 6 * 3];
            uint32_t v[6] = {keep_stat[0], keep_stat[1], keep_stat[2], keep_stat[3], keep.head.seq, keep_free()}, q;
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            for (q = 0; q < 6u; q++) {
                r[6 + 3 * q] = (uint8_t)(v[q] >> 14 & 127u);
                r[7 + 3 * q] = (uint8_t)(v[q] >> 7 & 127u);
                r[8 + 3 * q] = (uint8_t)(v[q] & 127u);
            }
            hal_sysex_out(r, sizeof r);
            break;
        }
        if (n == 6u && p[5] == 0x72u) {   /* drawing since the last time this was asked: frames, ms in all */
            uint8_t r[6 + 2 * 3];
            uint32_t v[2] = {app.draws, app.draw_ms}, q;
            app.draws = app.draw_ms = 0;
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            for (q = 0; q < 2u; q++) {
                r[6 + 3 * q] = (uint8_t)(v[q] >> 14 & 127u);
                r[7 + 3 * q] = (uint8_t)(v[q] >> 7 & 127u);
                r[8 + 3 * q] = (uint8_t)(v[q] & 127u);
            }
            hal_sysex_out(r, sizeof r);
            break;
        }
        if (n == 6u && p[5] == 0x73u) {   /* the recording over USB: hal_record_stat's nine */
            uint8_t r[6 + 9 * 3];
            uint32_t v[9], q;
            hal_record_stat(v);
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            for (q = 0; q < 9u; q++) {
                r[6 + 3 * q] = (uint8_t)(v[q] >> 14 & 127u);
                r[7 + 3 * q] = (uint8_t)(v[q] >> 7 & 127u);
                r[8 + 3 * q] = (uint8_t)(v[q] & 127u);
            }
            hal_sysex_out(r, sizeof r);
            break;
        }
        if (n == 6u && p[5] == 0x74u) {   /* where each lower key's firm presses land, as it has learnt it (touch.c): two sevens each; the TOUCH setting */
            static uint8_t r[7 + 2 * TOUCH_TOP0];
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            for (i = 0; i < TOUCH_TOP0; i++) {
                r[6 + 2 * i] = (uint8_t)(touch_firm(i) >> 7);
                r[7 + 2 * i] = (uint8_t)(touch_firm(i) & 127u);
            }
            r[6 + 2 * TOUCH_TOP0] = touch_feel;
            hal_sysex_out(r, sizeof r);
            break;
        }
        if (n == 6u && p[5] == 0x70u) {   /* the last presses as they were read (touch.c), and how many there were (0..119) */
            static uint8_t r[7 + sizeof touch_log];
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            r[6] = touch_logged;
            memcpy(r + 7, touch_log, sizeof touch_log);
            hal_sysex_out(r, sizeof r);
            break;
        }
        if (n == 6u && p[5] >= 0x50u && p[5] < 0x50u + 20u) {       /* a track's steps after the first sixteen, in five */
            static uint8_t r[6 + MORE_BLOB + 1];                    /* pieces of 24: 0x50 + 4 x piece + track */
            uint32_t s = 0;
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            memcpy(r + 6, &play.more[(p[5] - 0x50u) & 3u][(p[5] - 0x50u) / 4u * 24u], MORE_BLOB);
            for (i = 0; i < MORE_BLOB; i++) {
                r[6 + i] &= 127u;
                s += r[6 + i];
            }
            r[6 + MORE_BLOB] = (uint8_t)((0u - s) & 127u);
            hal_sysex_out(r, 7u + MORE_BLOB);
            break;
        }
        if (n == 6u && p[5] >= 0x40u && p[5] < 0x40u + SEQ_TRACKS) {   /* a track's kept sound: used, the place it is from (two */
            static uint8_t r[6 + TRK_BLOB + 1];                        /* bytes), its operators off, the voice, its settings */
            uint32_t t = p[5] - 0x40u, s = 0;
            uint8_t *d = r + 6;
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            memset(d, 0, TRK_BLOB);
            {   /* the picked track's is the sound in the hands, as it is now: a backup holds it, and a restore gives it back */
                static kept_t hands;
                const kept_t *e = 0;
                if (t == play.pattern) {
                    kept_from_hands(&hands);
                    e = &hands;
                } else if (trk[t].s.used && ((play.own >> t) & 1u)) {
                    e = &trk[t];
                }
                if (e) {
                    d[0] = 1;
                    d[1] = e->voice >> 7; d[2] = e->voice & 127u;
                    d[3] = e->op_off & 63u;
                    syn_pack(d + 4, e->s.patch);
                    sound_x(d + 4 + 128, &e->s);
                }
            }
            d[1] |= (uint8_t)((play.trate[t] % 6u + 1u) << 1);   /* its rate, + 1, above the place's high bit */
            d[1] |= (uint8_t)((uint32_t)clampi(play.bars, 1, 4) << 4);   /* and above it the loop's length (which of 1/2 1 2 4, + 1) */
            for (i = 0; i < TRK_BLOB; i++) {
                d[i] &= 127u;
                s += d[i];
            }
            d[TRK_BLOB] = (uint8_t)((0u - s) & 127u);
            hal_sysex_out(r, 7u + TRK_BLOB);
            break;
        }
        if (n == 6u && (p[5] < SEQ_TRACKS || p[5] == 0x7Fu)) {       /* a track's pattern; the settings */
            static uint8_t r[6 + sizeof(seq_pattern_t) + 1];
            uint32_t len, s = 0;
            r[0] = 0x7D; r[1] = 'o'; r[2] = 'r'; r[3] = 'b'; r[4] = 0x7D;
            r[5] = p[5];
            if (p[5] == 0x7Fu) {
                uint8_t *d = r + 6;
                d[0] = (uint8_t)(play.tempo >> 7); d[1] = (uint8_t)(play.tempo & 127u);
                d[2] = play.swing; d[3] = app.glide; d[4] = (uint8_t)(app.transpose + 64);
                d[5] = play.arp_mode; d[6] = play.arp_oct; d[7] = play.arp_rate; d[8] = play.arp_gate;
                d[9] = play.trate[play.pattern % SEQ_TRACKS]; d[10] = play.seq_gate;
                len = 11;
            } else {
                memcpy(r + 6, &play.pat[p[5]], sizeof(seq_pattern_t));
                len = sizeof(seq_pattern_t);
            }
            for (i = 0; i < len; i++) {
                r[6 + i] &= 127u;
                s += r[6 + i];
            }
            r[6 + len] = (uint8_t)((0u - s) & 127u);
            hal_sysex_out(r, 7u + len);
        }
        break;
    case 0x0A:
        if (n == 7u + MORE_BLOB && p[5] >= 0x50u && p[5] < 0x50u + 20u) {   /* the later steps (as 09 gives them) */
            const uint8_t *d = p + 6;
            seq_step_t st[24];
            uint32_t s = 0, lk;
            for (i = 0; i <= MORE_BLOB; i++)
                s += d[i];
            if (!(s & 127u)) {
                memcpy(st, d, sizeof st);
                for (i = 0; i < 24u; i++) {
                    st[i].n = step_clean(st[i].n);
                    st[i].off &= 127u;
                }
                lk = hal_lock();
                memcpy(&play.more[(p[5] - 0x50u) & 3u][(p[5] - 0x50u) / 4u * 24u], st, sizeof st);
                hal_unlock(lk);
                ok = 1;
            }
            imp_answer(0x0A, ok, imp.n, 0, 0);
            break;
        }
        if (n == 7u + TRK_BLOB && p[5] >= 0x40u && p[5] < 0x40u + SEQ_TRACKS) {   /* a track's kept sound (as 09 gives it) */
            const uint8_t *d = p + 6;
            uint32_t t = p[5] - 0x40u, s = 0, lk;
            for (i = 0; i <= TRK_BLOB; i++)
                s += d[i];
            if (!(s & 127u)) {
                if (((d[1] >> 1) & 7u) >= 1u && ((d[1] >> 1) & 7u) <= 6u)   /* its rate, if the message says it */
                    play.trate[t] = (uint8_t)(((d[1] >> 1) & 7u) - 1u);
                if (((d[1] >> 4) & 7u) >= 1u && ((d[1] >> 4) & 7u) <= 4u)   /* the loop's length */
                    play.bars = (uint8_t)((d[1] >> 4) & 7u);
                seq_relen();
                if (d[0] && t != play.pattern) {
                    memset(&trk[t], 0, sizeof trk[t]);
                    syn_unpack(trk[t].s.patch, d + 4);
                    syn_tidy(trk[t].s.patch);
                    x_sound(&trk[t].s, d + 4 + 128);
                    trk[t].s.used = 1;
                    trk[t].voice = (uint8_t)((d[1] & 1u) << 7 | (d[2] & 127u));
                    trk[t].op_off = d[3] & 63u;
                    trk_sound(t);
                    lk = hal_lock();
                    play.own |= (uint8_t)(1u << t);
                    hal_unlock(lk);
                } else if (d[0]) {        /* the picked track's: into the hands */
                    memset(&trk[t], 0, sizeof trk[t]);
                    syn_unpack(trk[t].s.patch, d + 4);
                    syn_tidy(trk[t].s.patch);
                    x_sound(&trk[t].s, d + 4 + 128);
                    trk[t].s.used = 1;
                    trk[t].voice = (uint8_t)((d[1] & 1u) << 7 | (d[2] & 127u));
                    trk[t].op_off = d[3] & 63u;
                    kept_to_hands(&trk[t]);
                    app_env_keep();
                    syn_cut();
                    app_apply();
                } else if (!d[0]) {       /* none: the track follows the keys */
                    lk = hal_lock();
                    play.own &= (uint8_t)~(1u << t);
                    hal_unlock(lk);
                    trk[t].s.used = 0;
                    fx_set_track(1u + t, 0, FX_USUAL);
                }
                ok = 1;
            }
            imp_answer(0x0A, ok, imp.n, 0, 0);
            break;
        }
        if (n >= 7u && (p[5] < SEQ_TRACKS || p[5] == 0x7Fu) &&
            n == 7u + (p[5] == 0x7Fu ? 11u : (uint32_t)sizeof(seq_pattern_t))) {
            const uint8_t *d = p + 6;
            uint32_t len = n - 7u, s = 0;
            for (i = 0; i <= len; i++)
                s += d[i];
            if (!(s & 127u)) {
                if (p[5] == 0x7Fu) {
                    play.tempo = (uint16_t)clampi((int32_t)d[0] << 7 | d[1], 30, 300);
                    play.swing = (uint8_t)clampi(d[2], 50, 75);
                    app.glide = (uint8_t)clampi(d[3], 0, 99);
                    app.transpose = (int8_t)clampi((int32_t)d[4] - 64, -12, 12);
                    play.arp_mode = d[5] % AM_COUNT;
                    play.arp_oct = (uint8_t)clampi(d[6], 1, 4);
                    play.arp_rate = d[7] % 6u;
                    play.arp_gate = (uint8_t)clampi(d[8], 20, 100);
                    for (i = 0; i < SEQ_TRACKS; i++)   /* (one rate: every track's; a track's own follows with its sound) */
                        play.trate[i] = d[9] % 6u;
                    play.seq_gate = (uint8_t)clampi(d[10], 20, 100);
                    app_apply();
                } else {
                    seq_pattern_t pt;
                    uint32_t lk;
                    memcpy(&pt, d, sizeof pt);
                    for (i = 0; i < SEQ_STEPS; i++) {
                        pt.step[i].n = step_clean(pt.step[i].n);
                        pt.step[i].off &= 127u;
                    }
                    lk = hal_lock();
                    play.pat[p[5]] = pt;
                    seq_relen();          /* (its length is what the loop and its rate make it) */
                    hal_unlock(lk);
                    if (app.cursor >= play.pat[p[5]].len && p[5] == play.pattern)
                        app.cursor = 0;
                }
                ok = 1;
            }
        }
        imp_answer(0x0A, ok, imp.n, 0, 0);
        break;
    case 0x0B:
        store_settings();
        ok = loop_saved(!store_put(0, (uint32_t)((uint8_t *)store.sound - (uint8_t *)&store)) &&
                        !store_put((uint32_t)((uint8_t *)&store.trk - (uint8_t *)&store), sizeof store.trk));
        imp_answer(0x0B, ok, imp.n, 0, 0);
        break;
    case 6:
        for (i = STOCK_VOICES, k = 0; i < NSLOTS; i++)
            k += store.sound[i].used;
        imp_answer(6, 1, k, app.voice, 0);
        break;
    }
}

static void app_init(void)
{
    static loop_t l, stored;
    uint32_t i, ours, renewed = 0, voice;
    memset(&app, 0, sizeof app);
    memset(&syn, 0, sizeof syn);
    kit_init();
    syn.master = 700;
    play_init();
    fx_init();
    if (hal_store_read(&store.magic, 0, sizeof store.magic))
        store.magic = 0;
    if (store.magic == STORE1_MAGIC && store_migrate())
        store.magic = 0;                  /* (not carried over: the factory's, and the old store stays as it is) */
    if (store.magic != STORE_MAGIC || hal_store_read(&store, 0, sizeof store) || store.magic != STORE_MAGIC) {
        store_factory();                  /* nothing kept: the factory's */
        store_whole = 0;
    } else {
        store_whole = 1;
        /* a place that is neither in use nor empty was never written (a store of which only pieces went into the
         * flash, before store_put): an instrument's gets its sound back, any other is empty. All of it is
         * written at the next save */
        for (i = 0; i < NSLOTS; i++) {
            if (store.sound[i].used == 1u || (i >= INSTR_N && !store.sound[i].used))
                continue;
            place_first(i);
            store_whole = 0;
        }
        for (i = 0; i < NSLOTS; i++)      /* (a store from before every sound was put in range on its way in) */
            if (store.sound[i].used == 1u)
                syn_tidy(store.sound[i].patch);
    }
    /* the loop that kept itself, if it belongs to this store: read as the store is, in its place, and then out again */
    keep_scan();
    loop_from_store(&stored);
    ours = keep.have && keep.head.base == keep_crc(0, &stored, sizeof stored) && keep_load(&l, sizeof l);
    if (ours)
        loop_to_store(&l);
    else if (keep.head.base == keep_crc(0, &stored, sizeof stored))
        keep.head.base = ~keep.head.base;   /* (this store's, but it cannot be read: not what comes back) */
    voice = store.voice;
    if (store.magic == STORE_MAGIC) {
        app.voice = store.voice;
        /* Retire only the exact standalone factory kit. Leave edits and unrelated
         * imports in 128 intact. Track snapshots follow their names below. */
        if (store.sound[127].used && !memcmp(&store.sound[127], &store.sound[KIT_FIRST], sizeof(sound_t)) &&
#ifdef WAS_N
            sound_was(&store.sound[KIT_FIRST], 0)) {
#else
            place_is_first(KIT_FIRST) && !store.sound[KIT_FIRST].tone && !store.sound[KIT_FIRST].attack &&
            !store.sound[KIT_FIRST].release && store.sound[KIT_FIRST].fx_on == KIT_FLAG &&
            !memcmp(store.sound[KIT_FIRST].fx_p, FX_USUAL, sizeof store.sound[KIT_FIRST].fx_p)) {
#endif
            place_first(127);
            if (app.voice == 127u)
                app.voice = KIT_FIRST;
            store_whole = 0;
        }
#ifdef WAS_N
        renewed = (uint32_t)store_retire();
#endif
        renewed |= (uint32_t)store_renew();
#ifdef PREV_N
        renewed |= (uint32_t)store_rebank();
#endif
        voice = app.voice;
        memcpy(play.pat, store.pat, sizeof play.pat);
        for (i = 0; i < SEQ_PATTERNS; i++) {
            if (i >= SEQ_TRACKS)          /* (what is left of sixteen patterns: nothing plays them; gone at the next SAVE) */
                memset(&play.pat[i], 0, sizeof play.pat[i]);
            play.pat[i].len = (uint8_t)clampi(play.pat[i].len ? play.pat[i].len : SEQ_STEPS, 1, i < SEQ_TRACKS ? SEQ_LONG : SEQ_STEPS);
        }
        play.tempo = (uint16_t)clampi(store.tempo, 30, 300);
        play.swing = (uint8_t)clampi(store.swing, 50, 75);
        app.glide = (uint8_t)clampi(store.glide, 0, 99);
        app.transpose = (int8_t)clampi(store.transpose, -12, 12);
        play.arp_mode = store.arp_mode % AM_COUNT;
        play.arp_oct = (uint8_t)clampi(store.arp_oct, 1, 4);
        play.arp_rate = store.arp_rate % 6u;
        play.arp_gate = (uint8_t)clampi(store.arp_gate, 20, 100);
        for (i = 0; i < SEQ_TRACKS; i++)
            play.trate[i] = store.seq_rate % 6u;
        play.seq_gate = (uint8_t)clampi(store.seq_gate, 20, 100);
    }
    if (store.magic == STORE_MAGIC && store.trk.magic == TRK_MAGIC) {   /* the tracks as they were: the picked one, the kept sounds */
        uint32_t t;
        play.pattern = store.trk.picked % SEQ_TRACKS;
        play.free = (store.trk.picked & TRK_FREE) != 0u;
        play.bars = store.trk.spare[1];
        memcpy(play.more, store.trk.more, sizeof play.more);   /* the tracks' steps after the first sixteen */
        for (t = 0; t < SEQ_TRACKS; t++)
            for (i = 0; i < SEQ_MORE; i++) {
                play.more[t][i].n = step_clean(play.more[t][i].n);
                play.more[t][i].off &= 127u;
            }
        for (t = 0; t < SEQ_TRACKS; t++) {
            if (store.trk.rate[t] >= 1u && store.trk.rate[t] <= 6u)
                play.trate[t] = (uint8_t)(store.trk.rate[t] - 1u);
            memcpy(&trk[t], &store.trk.t[t], sizeof trk[t]);
            trk[t].s.used = trk[t].s.used == 1u;
            if (trk[t].s.used)            /* (one not in use stays as it was kept: nothing to write again) */
                syn_tidy(trk[t].s.patch);
            if (trk[t].s.used)
                trk[t].voice = place_named(trk[t].voice, &trk[t].s);
            if (((store.trk.own >> t) & 1u) && trk[t].s.used && t != play.pattern) {
                play.own |= (uint8_t)(1u << t);
                trk_sound(t);
            }
        }
    }
    seq_relen();
    keys_load();                          /* the keys as they were learnt */
    app_load(store.magic == STORE_MAGIC ? voice : 0);
    if (store.magic == STORE_MAGIC && store.trk.magic == TRK_MAGIC && store.trk.spare[0] == 1u &&
        store.trk.t[play.pattern].s.used == 1u) {   /* the sound that was in the hands, as it was (not only its place's) */
        kept_t e;
        memcpy(&e, &store.trk.t[play.pattern], sizeof e);
        syn_tidy(e.s.patch);
        e.voice = place_named(e.voice, &e.s);
        if (store.sound[e.voice].used) {
            kept_to_hands(&e);
            app_env_keep();
            app_apply();
        }
    }
    if (renewed) {                        /* (all of it as it is now, the loop that kept itself too: places have moved) */
        store_settings();
        store_whole = loop_saved(!store_put_moved()) != 0;
    } else if (ours) {
        loop_to_store(&stored);
    }
    app.boot_until = hal_ms() + SPLASH_MS;
    app.boot_ms = hal_ms();
    app.reset_watch = 1;
}

/* ------------------------------------------------------------------ input --- */
/* what a button just changed, said large over the picture for a moment: REC / STEP / OFF, HOLD / LOOP, PLAY / STOP.
 * A state that changes what the keys do is not to be missed */
static void app_say(const char *word, uint16_t col)
{
    app.say = word;
    app.say_col = col;
    app.say_at = hal_ms() | 1u;
}

/* a mode (the arpeggiator, the sequencer) on or off: nothing left sounding, the transport stopped */
static void app_mode(uint32_t mode)
{
    uint32_t s = hal_lock();
    play.mode = (uint8_t)mode;
    play.playing = 0;
    play.nkeys = 0;
    play.hold = 0;
    play.arp_stop = 0;
    hal_unlock(s);
    play_restart();
    app.rec = app.rec_open = 0;
}

/* the arpeggiator on (its notes gone, no HOLD) or off, whatever the loop does */
static void app_arp(uint32_t on)
{
    uint32_t s = hal_lock();
    play.mode = (uint8_t)(on ? play.mode | PM_ARP : play.mode & ~PM_ARP);
    play.nkeys = 0;
    play.hold = 0;
    play.arp_stop = 0;
    hal_unlock(s);
    play_arp_restart();
}

/* ARP or SEQ pressed: its mode on. What runs goes on: the loop under a new arpeggio; under a new loop an arpeggio
 * that holds its notes, and then the keys are for playing (LOOP). What does not run ends */
static void app_mode_on(uint32_t mode)
{
    if (mode == PM_ARP && !(play.mode & PM_ARP)) {
        if ((play.mode & PM_SEQ) && play.playing && !play.open)
            app_arp(1);
        else
            app_mode(PM_ARP);
    } else if (mode == PM_SEQ && (play.mode & PM_ARP)) {
        uint32_t s;
        if (play.hold && play.nkeys) {
            s = hal_lock();
            play.mode |= PM_SEQ;
            play.hold = 2;
            hal_unlock(s);
        } else if (play.mode & PM_SEQ) {
            app_arp(0);
        } else {
            app_mode(PM_SEQ);
        }
    } else if (mode == PM_SEQ && !(play.mode & PM_SEQ)) {
        app_mode(PM_SEQ);
    }
}
static void app_mode_off(uint32_t mode)   /* held: off; the other goes on */
{
    if (mode == PM_ARP) {
        app_arp(0);
    } else {
        uint32_t s = hal_lock();
        play.mode &= (uint8_t)~PM_SEQ;
        play.playing = 0;
        hal_unlock(s);
        play_restart();
        app.rec = app.rec_open = 0;
    }
}

/* SEQ: a track as it was before the last thing done to it: before what was recorded since REC was switched on,
 * before it was emptied, before another was copied onto it. SEL + REC brings that back (and, again, what was
 * taken back) */
static struct { seq_step_t first[SEQ_STEPS], more[SEQ_MORE]; uint8_t track, rate, have, bars, made; uint16_t tempo; } take;   /* made: a free recording made the bars and the tempo anew since */
static void take_keep(uint32_t t)
{
    t %= SEQ_TRACKS;
    memcpy(take.first, play.pat[t].step, sizeof take.first);
    memcpy(take.more, play.more[t], sizeof take.more);
    take.track = (uint8_t)t;
    take.rate = play.trate[t];
    take.bars = play.bars;
    take.tempo = play.tempo;
    take.made = 0;
    take.have = 1;
    app.take_open = 1;
}
static void take_begin(void)              /* before a recording's first change to the picked track */
{
    if (!app.take_open)
        take_keep(play.pattern);
}
static int take_back(void)                /* 1: done */
{
    static seq_step_t first[SEQ_STEPS], more[SEQ_MORE];
    uint32_t t = take.track % SEQ_TRACKS, lk, rate = play.trate[t];
    if (!take.have || t != play.pattern)
        return 0;
    memcpy(first, play.pat[t].step, sizeof first);
    memcpy(more, play.more[t], sizeof more);
    lk = hal_lock();
    memcpy(play.pat[t].step, take.first, sizeof take.first);
    memcpy(play.more[t], take.more, sizeof take.more);
    play.trate[t] = take.rate;
    if (take.made) {                      /* the notes come back in the loop they were played in, unless others are in this one */
        uint32_t o, i, alone = 1, bars = play.bars, tempo = play.tempo;
        for (o = 0; o < SEQ_TRACKS; o++)
            for (i = 0; i < SEQ_LONG && o != t; i++)
                alone &= !step_n(seq_step(o, i));
        if (alone) {
            play.bars = take.bars;
            play.tempo = take.tempo;
            take.bars = (uint8_t)bars;
            take.tempo = (uint16_t)tempo;
        }
    }
    seq_relen();
    hal_unlock(lk);
    memcpy(take.first, first, sizeof first);
    memcpy(take.more, more, sizeof more);
    take.rate = (uint8_t)rate;
    app.take_open = 1;
    app.rec_open = 0;
    return 1;
}

/* a note more in a step (once), four at most. A step has one strength: its hardest key's */
static void step_add(seq_step_t *st, uint32_t note, uint32_t vel)
{
    uint32_t i, n = step_n(st), lv = !n || vel > step_vel(st) ? step_level(vel) : st->n >> 3;
    for (i = 0; i < n; i++)
        if (st->note[i] == note)
            break;
    if (i >= 4u)
        return;
    st->note[i] = (uint8_t)note;
    st->n = (uint8_t)((i < n ? n : n + 1u) | lv << 3);
}

/* SEQ, recording: a key into the step (stopped: the cursor's; playing: the one playing). The first key of
 * a chord empties the step; all keys up: the step is done and, stopped, the cursor moves on */
static void app_record(uint32_t note, uint32_t vel)
{
    seq_step_t *st;
    int layer = app.kit && play.playing;
    if (layer)
        app.rec_open = 0;                 /* a held hat must not pull the next kick back to its step */
    if (!app.rec_open)                    /* (a chord stays in the step its first key went into) */
        app.rec_step = (uint8_t)(play.playing ? seq_live_step(play.pattern) : app.cursor);
    if (!app.rec_open)
        app.rec_from = play.lpos;         /* (how long it is held: how long it lasts) */
    st = seq_step(play.pattern, app.rec_step);
    if (!app.rec_open) {
        take_begin();
        if (!layer)
            st->n = 0;
        st->off = 0;
        app.rec_open = 1;
    }
    if (layer) {                          /* overdub the other drums on the next pass */
        for (uint32_t i = 0; i < step_n(st); i++)
            if (st->note[i] == note) {
                if (vel > step_vel(st))
                    st->n = (uint8_t)(step_n(st) | step_level(vel) << 3);
                return;
            }
    }
    step_add(st, note, vel);
}

/* REC while the arpeggiator runs: what it plays goes into the picked track, a note a step, over what the step held (a
 * kit's drums are added). An empty track takes the arpeggiator's RATE first. The loop stands still: it starts, with it.
 * REC off: the arpeggio is in the loop now, so the arpeggiator lets its notes go */
static void arp_record(void)
{
    static uint8_t to;                    /* into which track */
    uint32_t t = play.pattern % SEQ_TRACKS, rec, lk, i;
    if (play.arec && t != to && app.rec) {   /* another track picked: it ends here, nothing is written over that one */
        app.rec = 0;
        app_say("OFF", C_GREY);
    }
    rec = app.rec == 1u && play.mode == (PM_ARP | PM_SEQ) && !play.open;
    if (rec && play.nkeys && !play.arp_stop && !play.playing) {
        play.playing = 1;
        play_restart();
        app.rec_open = 0;
    }
    rec = rec && play.playing;
    if (rec && (play.hold != 2u || play.nkeys) && play.trate[t] != play.arp_rate) {
        for (i = 0; i < SEQ_LONG && !step_n(seq_step(t, i)); i++)
            ;
        if (i == SEQ_LONG) {
            take_begin();
            lk = hal_lock();
            play.trate[t] = play.arp_rate;
            seq_relen();
            hal_unlock(lk);
        }
    }
    while (play.ar != play.aw) {
        uint32_t e = play.ar % 16u;
        if (play.arec && to == t) {       /* (the last ones too, when REC was switched off just now) */
            seq_step_t *st = seq_step(t, play.aev[e].step);
            uint32_t len = SEQ_BEAT * RATE_NUM[play.arp_rate % 6u] / RATE_DEN[play.arp_rate % 6u] / 100u * play.arp_gate;
            take_begin();
            if (!app.kit)
                st->n = 0;
            step_add(st, play.aev[e].note, play.aev[e].vel);
            st->off = (uint8_t)(app.kit ? 0u : (seq_steps_of(t, len) - 1u) << 1);
            app.arp_got = 1;
        }
        play.ar++;
    }
    if (!rec && app.arp_got) {
        app.arp_got = 0;
        if (play.mode == (PM_ARP | PM_SEQ)) {   /* (the looper switched off: nothing else plays it) */
            app.arp_was = play.nkeys;
            lk = hal_lock();
            play.nkeys = 0;
            hal_unlock(lk);
        }
    }
    if (!rec)
        play.arec_at = 0;
    to = (uint8_t)t;
    play.arec = (uint8_t)rec;
}

/* LENGTH on FREE, the loop empty: its first recording is played without a beat. The first key begins it, REC (or PLAY)
 * ends it on the "one", and what was played says how many bars that was and how fast. Until then the notes are kept
 * here with their times (in samples), then put on the steps next to them */
#define FREE_NOTES 128u
#define FREE_MAX (31u * AUDIO_FS)         /* the longest: four bars at the slowest TEMPO; it then ends by itself */
#define FREE_MIN (AUDIO_FS * 4u / 5u)     /* the shortest: a bar at the fastest */
#define FREE_CHORD (AUDIO_FS / 25u)       /* keys struck this close together are one step's */
static struct { struct { uint32_t at, held; uint8_t note, vel; } ev[FREE_NOTES]; uint32_t n; char said[10]; } take1;

static void free_begin(void)              /* the first key is down: its note follows */
{
    uint32_t lk;
    take1.n = 0;
    play.playing = 1;
    play_restart();
    lk = hal_lock();
    play.lpos = 0;
    play.opos = 0;
    play.open = 1;
    hal_unlock(lk);
}
static void free_key(uint32_t note, uint32_t vel)   /* a key down; vel 0: up */
{
    uint32_t i, now = play.opos;
    if (vel) {
        if (take1.n < FREE_NOTES) {
            i = take1.n++;
            take1.ev[i].at = now;
            take1.ev[i].held = 0;
            take1.ev[i].note = (uint8_t)note;
            take1.ev[i].vel = (uint8_t)vel;
        }
        return;
    }
    for (i = 0; i < take1.n; i++)
        if (take1.ev[i].note == note && !take1.ev[i].held)
            take1.ev[i].held = now > take1.ev[i].at ? now - take1.ev[i].at : 1u;
}
/* a time in a recording, on the clock of the loop it becomes; clock: that loop's clocks a sample, in 65536ths */
static uint32_t free_pos(uint32_t at, uint32_t clock) { return (uint32_t)((uint64_t)at * clock >> 16); }
static uint32_t free_clock(uint32_t len, uint32_t bars) { return (uint32_t)(((uint64_t)(4u * bars * SEQ_BEAT) << 16) / len); }
static uint32_t free_tempo(uint32_t len, uint32_t bars) { return (240u * AUDIO_FS * bars + len / 2u) / len; }
#define FREE_NONE 0xFFFFFFFFu
/* how badly what was played fits a loop of `len` samples and `bars` bars: how far the notes are from the steps, how many
 * are not on beats and half beats, and how far the tempo is from 100. Three bars only when that fits clearly better */
static uint32_t free_cost(uint32_t len, uint32_t bars)
{
    uint32_t tempo = free_tempo(len, bars), t = play.pattern % SEQ_TRACKS, clock, step, on, off = 0, i;
    if (tempo < 30u || tempo > 300u)
        return FREE_NONE;
    clock = free_clock(len, bars);
    step = SEQ_BEAT / RATE_DEN[play.trate[t] % 6u];
    on = 2u * step / 100u * play.swing;
    for (i = 0; i < take1.n; i++) {
        uint32_t pos = free_pos(take1.ev[i].at, clock), late, s = seq_near(t, pos, &late), w = pos % SEQ_BEAT, at;
        at = s / 2u * 2u * step + (s & 1u ? on : 0u);         /* that step's own place */
        off += 2u * ((at > pos ? at - pos : pos - at) / (step / 256u));
        if (w >= SEQ_BEAT / 8u && w < SEQ_BEAT / 8u * 7u)     /* not on a beat; not on its half either */
            off += w >= SEQ_BEAT / 8u * 3u && w < SEQ_BEAT / 8u * 5u ? 80u : 160u;
    }
    return off / (take1.n ? take1.n : 1u) + ((tempo > 100u ? tempo * 256u / 100u : 100u * 256u / tempo) - 256u) / 2u + (bars == 3u ? 60u : 0u);
}
/* REC was pressed after `len` samples: how many bars that was and, in *one, where its "one" was. A finger is early or late
 * by up to a quarter of a second, so the notes say it too: the end is moved to where they fit best, the less the better */
#define FREE_LATE (AUDIO_FS / 4u)
#define FREE_GRID (AUDIO_FS / 100u)
static uint32_t free_bars(uint32_t len, uint32_t *one)
{
    uint32_t bars, best = 1, least = FREE_NONE, most = len / 8u < FREE_LATE ? len / 8u : FREE_LATE, fine;
    *one = len;
    for (fine = 0; fine < 2u; fine++) {                       /* every 10 ms; then round the best, every 2 */
        uint32_t mid = *one, reach = fine ? FREE_GRID * 4u / 5u : most / FREE_GRID * FREE_GRID, grid = fine ? FREE_GRID / 5u : FREE_GRID, d, was = best;
        for (bars = fine ? was : 1u; bars <= (fine ? was : 4u); bars++)
            for (d = 0; d <= 2u * reach; d += grid) {
                uint32_t to = mid - reach + d, cost, ms = (to > len ? to - len : len - to) / (AUDIO_FS / 1000u);
                if (to < FREE_MIN)
                    continue;
                cost = free_cost(to, bars);
                if (cost == FREE_NONE)
                    continue;
                cost += ms * ms / 400u;
                if (cost < least) {
                    least = cost;
                    best = bars;
                    *one = to;
                }
            }
    }
    return best;
}
static void free_end(void)                /* it is a loop now, and goes on from its first step */
{
    uint32_t len = play.opos, t = play.pattern % SEQ_TRACKS, i, late, early = 0, s = 0, from = 0, lk, clock, loop, now, last = 0;
    if (len < FREE_MIN)
        len = FREE_MIN;
    if (!app.take_open)
        take_keep(t);                     /* (SEL + REC takes it back) */
    take.made = 1;
    play.bars = (uint8_t)free_bars(len, &len);
    clock = free_clock(len, play.bars);
    loop = 4u * play.bars * SEQ_BEAT;
    play.tempo = (uint16_t)clampi((int32_t)free_tempo(len, play.bars), 30, 300);
    seq_relen();
    for (i = 0; i < take1.n; i++) {
        uint32_t at = take1.ev[i].at, held = take1.ev[i].held;
        seq_step_t *st;
        if (!i || at - from > FREE_CHORD) {
            from = at;
            s = last = seq_near(t, free_pos(at, clock), &late);
        }
        if (s == play.pat[t].len) {       /* round the end: the next time round's first, which is there already */
            early = 1;
            continue;
        }
        s %= play.pat[t].len;             /* (REC was late, and the next time round had begun) */
        st = seq_step(t, s);
        if (!step_n(st))
            st->off = 0;
        step_add(st, take1.ev[i].note, take1.ev[i].vel);
        if (!app.kit) {                   /* (one still held lasts to the end) */
            uint32_t l = seq_steps_of(t, free_pos(held ? held : len > at ? len - at : 1u, clock));
            if (l > step_len(st))
                st->off = (uint8_t)((l - 1u) << 1);
        }
    }
    now = play.opos;
    play_restart();
    lk = hal_lock();
    play.mute &= (uint8_t)~(1u << t);     /* (it is there to be heard) */
    /* it goes on in the player's time, not from when the finger came down. REC a little late: that far into its first
     * step, which is heard now; a little early: the end of the last round, in silence, and then the first step */
    if (play.playing) {
        play.lpos = now >= len ? free_pos(now - len, clock) : loop - free_pos(len - now, clock);
        s = seq_near(t, play.lpos, &late) - late;
        if (now < len || early) {
            play.tstep[t] = s + 1u;       /* (its first step was played by hand just now) */
        } else if (s) {
            /* (later than a step: from that step's end, so that its first note is not lost) */
            play.lpos = 2u * SEQ_BEAT * RATE_NUM[play.trate[t] % 6u] / RATE_DEN[play.trate[t] % 6u] / 100u * play.swing - 1u;
            s = 0;
        }
        if (last == s + 1u + (now < len ? 0u : play.pat[t].len))   /* the last note came a little before its step: not again */
            play.tskip[t] = (uint8_t)(last % play.pat[t].len + 1u);
    }
    hal_unlock(lk);
    app.cursor = 0;
    app.rec_open = 0;
    g_int(take1.said, play.tempo);
    strcat(take1.said, " BPM");
    app_say(take1.said, C_WHITE);
}
/* the loop plays and has just lost its last note: with LENGTH on FREE it stops, for another first recording */
static void free_again(void)
{
    if (play.free && play.playing && seq_empty()) {
        play.playing = 0;
        play_restart();
        app.cursor = 0;
    }
}

/* SEL was pressed to be held with REC, SELECT or a key: what the press itself did is taken back */
static void app_sel_undo(void)
{
    if (app.sel_did == 2u)
        seq_step(play.pattern, app.sel_at)->off ^= 1u;
    app.sel_did = 0;
}

/* SEL held while the loop plays, on SEQ and HOME: the lowest four white keys are the four tracks */
static const uint8_t TRACK_KEY[SEQ_TRACKS] = {0, 2, 4, 6};
static int app_track_keys(void)
{
    return ((app.buttons >> B_SEL) & 1u) && (play.mode & PM_SEQ) && play.playing && !play.open && (app.page == PG_SEQ || app.page == PG_HOME);
}
/* track t is drawn silent: one waiting for the bar goes to and fro between the two */
static uint32_t track_dark(uint32_t t)
{
    return ((play.mute >> t) ^ ((play.flip >> t) & (hal_ms() / 160u))) & 1u;
}

static void app_input(void)
{
    hal_input_t in;
    uint32_t k, pressed, released, changed = 0, arp_play;
    hal_input(&in);
    syn.master = in.master;
    if (!in.battery && app.battery && !in.usb_power)
        app.low_until = hal_ms() + 2500u; /* it just ran low: said once, large */
    app.battery = (uint8_t)in.battery;
    app.usb_power = (uint8_t)in.usb_power;
    pressed = in.buttons & ~app.buttons;
    released = app.buttons & ~in.buttons;
    app.buttons = in.buttons;
    if (pressed || (in.keys & ~app.keys))
        app.boot_until = hal_ms();        /* (the start-up screen: over at the first touch) */
    for (k = 0, changed = 0; k < NE; k++)
        changed |= in.enc[k] != 0;
    if (changed || in.keys || in.buttons)
        app.touched = hal_ms();           /* (HOME's slow turn waits for the panel to be left alone) */
    changed = 0;
    if (pressed & (1u << B_OCTDN))
        app.octave = (int8_t)clampi(app.octave - 1, -3, 3);
    if (pressed & (1u << B_OCTUP))
        app.octave = (int8_t)clampi(app.octave + 1, -3, 3);
    if ((pressed & (1u << B_OCTDN | 1u << B_OCTUP)) && (in.buttons & (1u << B_OCTDN)) && (in.buttons & (1u << B_OCTUP)))
        app.octave = 0;                   /* both: the middle */
    if (pressed & (1u << B_OCTDN | 1u << B_OCTUP))
        app.oct_until = hal_ms() + 1000u; /* (no LED says it: the screen does, for a second) */

    if (app.reset_watch) {                /* SAVE held while switching on, and 1.5 s on: the factory's sounds and */
        app.save_t0 = 1;                  /* no patterns, stored (the instrument's settings stay as they are) */
        if (!(in.buttons & (1u << B_SAVE))) {
            app.reset_watch = 0;
        } else if (hal_ms() - app.boot_ms > 1500u) {
            app.reset_watch = 0;
            store_factory();
            memset(play.pat, 0, sizeof play.pat);
            memset(play.more, 0, sizeof play.more);
            for (k = 0; k < SEQ_PATTERNS; k++)
                play.pat[k].len = SEQ_STEPS;
            for (k = 0; k < SEQ_TRACKS; k++)
                play.trate[k] = 3;
            play.bars = 1;
            play.free = 0;
            seq_relen();
            memset(edits, 0, sizeof edits);
            undone.s.used = 0;
            app_load(0);
            store_settings();
            loop_saved(!store_put(0, sizeof store));
            app.note = "FACTORY RESET";
            app.note_until = hal_ms() + 2500u;
            app_say("FACTORY RESET", C_ORANGE);
        }
    }
    if ((play.mode & PM_SEQ) && app.page == PG_SEQ) {   /* SEQ: REC held 0.7 s empties the picked track, playing or not (the others go on) */
        if (!(in.buttons & (1u << B_REC))) {
            app.rec_t0 = 0;
            app.arp_was = 0;
        } else if (in.buttons & (1u << B_SEL)) {
            app.rec_t0 = 1;               /* (SEL + REC: not this) */
        } else if (!app.rec_t0) {
            app.rec_t0 = hal_ms() | 2u;
        } else if (app.rec_t0 != 1u && (int32_t)(hal_ms() - app.rec_t0) > 700) {
            seq_pattern_t *pt = &play.pat[play.pattern];
            app.rec_t0 = 1;
            take_keep(play.pattern);      /* (SEL + REC brings it back) */
            memset(pt->step, 0, sizeof pt->step);
            memset(play.more[play.pattern % SEQ_TRACKS], 0, sizeof play.more[0]);
            if (!play.playing)
                app.cursor = 0;
            if (app.arp_was && (play.mode & PM_ARP) && !play.nkeys)
                play.nkeys = app.arp_was;   /* (the arpeggio that was being recorded, too: this press let it go) */
            app.arp_was = 0;
            app.rec = app.rec_was ? app.rec_was : 1u;   /* (and ready to be filled again, the way it was being filled) */
            app.rec_open = 0;
            app.note = "CLEARED";
            app.note_until = hal_ms() + 1200u;
            app_say("CLEARED", C_ORANGE);
            free_again();
        }
    }
    /* Hold SAVE for 0.7 s. On SEQ only the tracks and settings are stored. Elsewhere
     * app_save also stores the sound, copying a built-in instrument to a free place. */
    if (!(in.buttons & (1u << B_SAVE))) {
        app.save_t0 = 0;
    } else if (!app.save_t0) {
        app.save_t0 = hal_ms() | 2u;
    } else if (app.save_t0 != 1u && !app.reset_watch && (int32_t)(hal_ms() - app.save_t0) > 700) {   /* (held since switching on: that is the factory reset) */
        app.save_t0 = 1;
        keys_save();
        if (app.page == PG_SEQ) {
            store_settings();
            if (loop_saved(!store_put(0, (uint32_t)((uint8_t *)store.sound - (uint8_t *)&store)) &&
                           !store_put((uint32_t)((uint8_t *)&store.trk - (uint8_t *)&store), sizeof store.trk))) {
                app.seq_saved_until = hal_ms() + 1800u;
                app_say("SAVED", C_GREEN);
            } else {
                app_say("NOT SAVED", C_RED);
            }
        } else {
            app_save(app.voice);
        }
    }

    /* HOME, SEL held (while the loop plays longer: SEL and a key are its mutes): the sound before the edits. Anything
     * else that is touched meanwhile is for the sound as it is */
    if (!(in.buttons & (1u << B_SEL))) {
        cmp_let_go();
        app.cmp_t0 = 0;
    } else if ((pressed & (1u << B_HOME)) && !(pressed & (1u << B_SEL)) && app.page == PG_HOME) {
        app.cmp_t0 = 1;
        cmp_undo();
    } else {
        uint32_t other = (in.buttons & ~(1u << B_SEL)) | (app_track_keys() ? in.keys & ~app.keys : 0u);
        for (k = 0; k < NE; k++)
            other |= in.enc[k] != 0;
        if (other || app.page != PG_HOME) {
            cmp_let_go();
            app.cmp_t0 = 1;
        } else if (pressed & (1u << B_SEL)) {
            app.cmp_t0 = hal_ms() | 2u;
        } else if (app.cmp_t0 > 1u && (int32_t)(hal_ms() - app.cmp_t0) > (app_track_keys() ? 700 : 350)) {
            app.cmp_t0 = 1;
            if (hands_other())
                cmp_start();
        }
    }

    /* the page buttons. ARP and SEQ also switch their mode on; only holding the button
     * switches it off again, so it goes on running under the other pages */
    for (k = 0; k < NPAGES; k++) {
        if (!(pressed & (1u << PAGES[k].button)))
            continue;
        if (k == PG_ARP || k == PG_SEQ) {
            app_mode_on(k == PG_ARP ? PM_ARP : PM_SEQ);
            app.mode_t0 = hal_ms() | 2u;
        }
        if (app.page != k)
            app.hot_until = hal_ms() - 1000u;   /* (a knob turned on the page before says nothing about this one) */
        app.page = (uint8_t)k;
        app.vals_until = hal_ms() + (k == PG_GLO ? 2000u : 0u);   /* (GLO: how it is set, to be read without turning anything) */
    }
    if (!(in.buttons & (1u << B_SEL)) || app.page != PG_ARP) {   /* ARP: SEL held 0.7 s: no HOLD, no LOOP, the notes let go: */
        app.sel_t0 = 0;                                          /* it plays the keys held down, as at first */
    } else if (!app.sel_t0) {
        app.sel_t0 = hal_ms() | 2u;
    } else if (app.sel_t0 != 1u && (int32_t)(hal_ms() - app.sel_t0) > 700) {
        uint32_t lk = hal_lock();
        app.sel_t0 = 1;
        play.hold = 0;
        play.nkeys = 0;
        hal_unlock(lk);
        play_arp_restart();
        app_say("OFF", C_GREY);
    }
    if (!(in.buttons & (1u << B_FX))) {   /* FX held 0.7 s: every effect off */
        app.fx_t0 = 0;
    } else if (!app.fx_t0) {
        app.fx_t0 = hal_ms() | 2u;
    } else if (app.fx_t0 != 1u && (int32_t)(hal_ms() - app.fx_t0) > 700) {
        app.fx_t0 = 1;
        app.fx_down = 0;
        fx.tail = 0;
        memset(fx.all_on, 0, sizeof fx.all_on);   /* (ALL's always: it is over everything; the sound's unless the page is about ALL) */
        if (!app.fx_all)
            memset(fx.on, 0, sizeof fx.on);
    }
    if (!(in.buttons & (1u << B_ARP | 1u << B_SEQ))) {   /* ARP or SEQ held 0.7 s: that mode off, and HOME */
        app.mode_t0 = 0;
    } else if (app.mode_t0 > 1u && (int32_t)(hal_ms() - app.mode_t0) > 700) {
        uint32_t mode = in.buttons & (1u << B_ARP) ? PM_ARP : PM_SEQ;
        app.mode_t0 = 1;
        if (play.mode & mode) {
            app_mode_off(mode);
            app.page = PG_HOME;
        }
    }
    /* PLAY / STOP: the arpeggiator's when it runs alone, and on its page; else the loop's */
    arp_play = (play.mode & PM_ARP) && (!(play.mode & PM_SEQ) || app.page == PG_ARP);
    if (arp_play && (pressed & (1u << B_PLAY))) {              /* the arpeggiator stops with its notes */
        play.arp_stop = !play.arp_stop;                        /* kept, and starts again from the first */
        play_arp_restart();
        app_say(play.arp_stop ? "STOP" : "PLAY", play.arp_stop ? C_ORANGE : C_WHITE);
    }
    if (play.mode & PM_SEQ) {             /* the transport */
        if (play.open && app.page == PG_SEQ)
            in.enc[EN_SELECT] = 0;        /* (a free recording stays on its track) */
        if (play.open && play.opos >= FREE_MAX) {
            free_end();
            app.rec = 0;
        }
        if ((pressed & (1u << B_PLAY)) && !arp_play) {
            if (play.open) {              /* (a free recording ends here too, and stands still: nothing of it sounds) */
                play.playing = 0;
                free_end();
                play_restart();
            } else if (play_stop()) {     /* it stops with the bar; nothing more is recorded */
                app_say("STOP", C_ORANGE);
            } else {
                play.playing = !play.playing;
                play_restart();
            }
            if ((!play.playing || play.stop) && app.rec == 1u)
                app.rec = 0;              /* stopped: the keys play again without starting the loop */
        }
        /* REC. Once: REC, the loop is recorded as it is played; stopped, it waits: the first key starts the loop
         * and is its first note. Again: STEP, key by key into the steps, the loop standing still. Again: off.
         * While the loop plays: recording on and off */
        if ((pressed & (1u << B_REC)) && (in.buttons & (1u << B_SEL)) && app.page == PG_SEQ) {
            /* SEL held, REC: the picked track as it was before the last recording (or emptying, or copy); again:
             * as it was before that was taken back */
            app_sel_undo();
            if (play.arec) {              /* an arpeggio is being recorded: that ends, or it would write on; it plays on */
                app.rec = 0;
                app.arp_got = 0;
                play.arec = 0;
                play.ar = play.aw;
            }
            if (play.open) {              /* a free recording: away with it, and ready for the next */
                play.playing = 0;
                play_restart();
                app.note = "TAKEN BACK";
            } else {
                app.note = take_back() ? "TAKEN BACK" : "NOTHING TO TAKE BACK";
            }
            app.note_until = hal_ms() + 1200u;
            if (app.note[0] == 'T')
                app_say("TAKEN BACK", C_WHITE);
            else
                app_say("NOTHING", C_GREY);
            free_again();
        } else if (play.open && (pressed & (1u << B_REC))) {   /* a free recording ends: the loop goes round */
            free_end();
            app.rec_was = app.rec;
            app.rec = 0;
        } else if (pressed & (1u << B_REC)) {
            if (!app.rec)
                app.take_open = 0;        /* a recording begins: what the track holds now is what SEL + REC brings back */
            play.stop = 0;                /* (it was to stop with the bar: it goes on) */
            app.rec_was = app.rec;
            app.rec = (uint8_t)(play.playing ? !app.rec : (app.rec + 1u) % 3u);
            app.rec_open = 0;
            app_say(app.rec == 2u ? "STEP" : app.rec ? "REC" : "OFF", app.rec ? C_RED : C_GREY);
        }
    }

    /* SELECT: which one the page is about; SEL: that one off and on */
    if (in.enc[EN_SELECT] && (app.page == PG_EDIT || app.page == PG_ENV))
        app.vals_until = hal_ms() + 1500u;
    if (in.enc[EN_SELECT] && (app.page == PG_EDIT || app.page == PG_ENV))
        app.op = (uint8_t)clampi(app.op + (in.enc[EN_SELECT] > 0 ? 1 : -1), 0, 5);
    if (in.enc[EN_SELECT] && app.page == PG_SEQ && (in.buttons & (1u << B_SEL)) && !(pressed & (1u << B_SEL))) {
        /* SEL held, SELECT: the picked track's notes (and its rate) onto the next track that way, over what it
         * held, and on to it: the same line to give another sound. SEL + REC there takes it back */
        uint32_t from = play.pattern, to = (uint32_t)clampi((int32_t)from + (in.enc[EN_SELECT] > 0 ? 1 : -1), 0, SEQ_TRACKS - 1), lk;
        app_sel_undo();
        if (to != from) {
            take_keep(to);
            lk = hal_lock();
            memcpy(play.pat[to].step, play.pat[from].step, sizeof play.pat[to].step);
            memcpy(play.more[to], play.more[from], sizeof play.more[to]);
            play.trate[to] = play.trate[from];
            seq_relen();
            hal_unlock(lk);
            app_track(to);
            app.take_open = 1;            /* (app_track begins anew: here what is kept is what the copy replaced) */
            app.cursor = 0;
            app.rec_open = 0;
            app.note = "COPIED";
            app.note_until = hal_ms() + 1200u;
            app_say("COPIED", C_WHITE);
        }
    } else if (in.enc[EN_SELECT] && app.page == PG_SEQ) {   /* SELECT picks what the page is about, as on the others: the track */
        app.take_open = 0;
        app_track((uint32_t)clampi((int32_t)play.pattern + (in.enc[EN_SELECT] > 0 ? 1 : -1), 0, SEQ_TRACKS - 1));
        app.cursor = 0;
        app.rec_open = 0;
    }
    if (app.fx_down && (!(in.buttons & (1u << B_SEL)) || app.page != PG_FX || in.enc[EN_SELECT]))
        fx_let_go();
    if (app.fx_to && (app.page != PG_FX || pressed || (in.keys & ~app.keys) || hal_ms() - app.fx_to_at > 220u))
        fx_pick();
    if (in.enc[EN_SELECT] && app.page == PG_FX)
        app.fx_sel = (uint8_t)clampi(app.fx_sel + (in.enc[EN_SELECT] > 0 ? 1 : -1), 0, (app.fx_all ? FX_ALL_N : FX_N) - 1);
    if (in.enc[EN_SELECT] && app.page == PG_GLO) {   /* how the keys feel; it keeps itself (keys_keep) */
        uint32_t to = (uint32_t)clampi((int32_t)touch_feel + (in.enc[EN_SELECT] > 0 ? 1 : -1), 0, (int32_t)TOUCH_FEELS - 1);
        if (to != touch_feel)
            touch_set_feel(to);
        app_say(FEEL_NAME[touch_feel], C_WHITE);
    }
    if ((released & (1u << B_SEL)) && app.sel_did == 1u) {   /* SEL pressed and let go: the picked track, at once */
        app.sel_did = 0;
        if (app.page == PG_SEQ && (play.mode & PM_SEQ) && play.playing) {
            uint32_t lk = hal_lock(), bit = 1u << play.pattern;
            play.mute ^= (uint8_t)bit;
            play.flip &= (uint8_t)~bit;
            hal_unlock(lk);
            if (play.mute & bit)
                app_say("MUTE", C_GREY);
            else
                app_say("ON", C_WHITE);
        }
    }
    if (pressed & (1u << B_SEL)) {
        app.sel_did = 0;
        if (app.page == PG_FX) {
            fx_flip(app.fx_all);
            app.fx_down = hal_ms() | 1u;
            app.fx_down_all = app.fx_all;
        } else if (app.page == PG_EDIT || app.page == PG_ENV) {
            app.op_off ^= (uint8_t)(1u << app.op);
            changed = 1;
        } else if (app.page == PG_ARP) {
            /* HOLD: the keys collect notes; again, LOOP: the notes go round and the keys play over them; again,
             * HOLD: to change them. SEL held: neither, the notes let go (below) */
            play.hold = play.hold == 1u ? 2u : 1u;
            app_say(play.hold == 2u ? "LOOP" : "HOLD", C_WHITE);
        } else if (app.page == PG_SEQ) {  /* playing: the picked track silent and back (when SEL is let go: above); recording: a rest; else: the cursor's step */
            if (play.open) {
                ;                         /* (a free recording: no track to silence yet) */
            } else if (play.playing) {
                app.sel_did = 1;
            } else if (app.rec == 2u) {   /* recording step by step: a rest. The step is left empty and the cursor moves on */
                seq_step_t *st = seq_step(play.pattern, app.cursor);
                take_begin();
                st->n = 0;
                st->off = 0;
                app.cursor = (uint8_t)((app.cursor + 1u) % play.pat[play.pattern].len);
                app.rec_open = 0;
            } else {
                seq_step(play.pattern, app.cursor)->off ^= 1u;
                app.sel_did = 2;
                app.sel_at = app.cursor;
            }
        }
    }

    /* SEL held, a track's key: that track silent, or back, from the next bar on; again before it: not. No key pressed
     * meanwhile is a note */
    app.swallow &= in.keys;
    if (app_track_keys()) {
        uint32_t down = in.keys & ~app.keys & ~app.swallow;
        app.swallow |= down;
        for (k = 0; k < SEQ_TRACKS; k++)
            if ((down >> TRACK_KEY[k]) & 1u) {
                static const char *const OFF[SEQ_TRACKS] = {"MUTE 1", "MUTE 2", "MUTE 3", "MUTE 4"}, *const ON[SEQ_TRACKS] = {"ON 1", "ON 2", "ON 3", "ON 4"};
                uint32_t lk = hal_lock(), off;
                play.flip ^= (uint8_t)(1u << k);
                off = ((uint32_t)(play.mute ^ play.flip) >> k) & 1u;
                hal_unlock(lk);
                app_say(off ? OFF[k] : ON[k], off ? C_GREY : C_WHITE);
            }
        if (down)
            app_sel_undo();
    }
    in.keys &= ~app.swallow;

    /* the keys: to the arpeggiator when it is on, else they play (and, recording, go into the pattern). The
     * arpeggiator and the pattern get the key itself: the octave and TRANSP are added as they play, so both
     * move what is running */
    arp_record();
    play.click = (play.mode & PM_SEQ) && app.rec == 1u && !play.open;   /* recording the loop as it is played: the beat is heard */
    if (play.shift != (int8_t)(12 * app.octave + app.transpose)) {
        play.shift = (int8_t)(12 * app.octave + app.transpose);
        for (k = 0; k < NKEYS; k++)       /* the notes held under the keys move with it */
            if (!app.kit && ((app.keys >> k) & 1u) && app.key_live[k]) {
                uint8_t to = (uint8_t)clampi(KEY_LOWEST + (int32_t)k + play.shift, 0, 127);
                syn_move(app.key_note[k], to);
                app.key_note[k] = to;
            }
    }
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((in.keys & bit) && !(app.keys & bit)) {
            app.key_note[k] = (uint8_t)clampi(KEY_LOWEST + (int32_t)k + (app.kit ? 0 : play.shift), 0, 127);
            app.glo_key = (int8_t)((int32_t)k - NKEYS / 2);
            app.glo_key_ms = hal_ms() | 1u;
            app.key_live[k] = !((play.mode & PM_ARP) && play.hold != 2u);
            if (!app.key_live[k]) {
                play_arp_key(KEY_LOWEST + k, in.vel[k] ? in.vel[k] : 100u, 1);
            } else {
                if (app.kit) {
                    app.note = pads[app.key_note[k] % 12u].label;
                    app.note_until = hal_ms() + 450u;
                }
                syn_note(app.key_note[k], in.vel[k] ? in.vel[k] : 100u);   /* as hard as it was struck */
                if ((play.mode & PM_SEQ) && app.rec) {
                    if (app.rec == 1u && !play.playing && seq_free())   /* ... or a free recording */
                        free_begin();
                    if (app.rec == 1u && !play.playing) {   /* REC was waiting: the loop starts with this key */
                        uint32_t lock;
                        play.playing = 1;
                        play_restart();
                        lock = hal_lock();
                        play.tstep[play.pattern % SEQ_TRACKS] = 1;   /* (its first step is this key: not played twice) */
                        hal_unlock(lock);
                        app.rec_open = 0;
                    }
                    if (play.open)
                        free_key(KEY_LOWEST + k, in.vel[k] ? in.vel[k] : 100u);
                    else
                        app_record(KEY_LOWEST + k, in.vel[k] ? in.vel[k] : 100u);
                }
            }
        } else if (!(in.keys & bit) && (app.keys & bit)) {
            if (!app.key_live[k])
                play_arp_key(KEY_LOWEST + k, 0, 0);
            else
                syn_note(app.key_note[k], 0);
            if (play.open)
                free_key(KEY_LOWEST + k, 0);
        }
    }
    if (app.keys && !in.keys) {           /* the last key up */
        if (app.rec_open) {
            app.rec_open = 0;
            if (play.playing && !app.kit) {   /* played into the loop: the step's notes last as long as they were held */
                seq_step_t *st = seq_step(play.pattern, app.rec_step);
                st->off = (uint8_t)((st->off & 1u) | (seq_held_steps(play.pattern, app.rec_from) - 1u) << 1);
            }
            if (!play.playing)
                app.cursor = (uint8_t)((app.cursor + 1u) % play.pat[play.pattern].len);
        }
    }
    app.keys = in.keys;
    /* PRESSURE: a held key that is leant on, to its note (synth.c) and out as that note's aftertouch: when it has
     * moved by 2 of 127, every 15 ms at most; that it is over, at once. Not for a kit's pads, nor for keys that only
     * feed the arpeggiator (their notes are not theirs) */
    for (k = 0; k < NKEYS; k++) {
        static uint8_t said[NKEYS], sent[NKEYS];
        static uint32_t at[NKEYS];
        uint32_t p = ((in.keys >> k) & 1u) && app.key_live[k] && !app.kit ? in.press[k] : 0u, now = hal_ms();
        if (p != said[k]) {
            syn.press[app.key_note[k] & 127u] = said[k] = (uint8_t)p;
        }
        if (p != sent[k] && (!p || ((p > sent[k] ? p - sent[k] : sent[k] - p) >= 2u && now - at[k] >= 15u))) {
            hal_midi_out(0xA0u, app.key_note[k] & 127u, p);
            sent[k] = (uint8_t)p;
            at[k] = now;
        }
    }

    if (app.fx_to && (in.enc[EN_PRESET] || in.enc[EN_ALGO] || in.enc[EN_K1] || in.enc[EN_K1 + 1] || in.enc[EN_K1 + 2]))
        fx_pick();
    if (in.enc[EN_PRESET]) {              /* PRESETS: the next instrument, in the version it was last in; after them your sounds */
        app_pick(preset_step(in.enc[EN_PRESET] > 0));
        voice_out();
        app.ver_t0 = hal_ms() | 1u;
        if (!app.still) {                 /* the new sound arrives: its operators open out from the middle, swinging in */
            app.pre_t0 = hal_ms() | 1u;   /* the way the knob went, and its number stands in the ring for a moment */
            orbits_enter(in.enc[EN_PRESET] > 0 ? -1 : 1);
        }
    }
    if (in.enc[EN_ALGO] && PLAYED() && app.voice < INSTR_N) {   /* ALGORITHM where one plays: the instrument's next version */
        uint32_t fam = app.voice / INSTR_VER, ver = app.voice % INSTR_VER;
        do
            ver = (ver + (in.enc[EN_ALGO] > 0 ? 1u : INSTR_VER - 1u)) % INSTR_VER;
        while (!store.sound[fam * INSTR_VER + ver].used);
        app_pick(fam * INSTR_VER + ver);
        voice_out();
        app.ver_t0 = hal_ms() | 1u;
        if (!app.still)
            app.push = clampi(app.push + (in.enc[EN_ALGO] > 0 ? ORBIT_PUSH : -ORBIT_PUSH), -3 * ORBIT_PUSH, 3 * ORBIT_PUSH);
    } else if (in.enc[EN_ALGO]) {         /* else the sound's own: how its operators are wired */
        app.base[FP_ALG] = (uint8_t)(((app.base[FP_ALG] & 31u) + (in.enc[EN_ALGO] > 0 ? 1u : 31u)) % 32u);   /* round: 32 is next to 1 */
        app.alg_until = hal_ms() + 1000u;
        if (!app.still)                   /* the operators are pushed along their orbits, the way the knob went, and swing back */
            app.push = clampi(app.push + (in.enc[EN_ALGO] > 0 ? ORBIT_PUSH : -ORBIT_PUSH), -3 * ORBIT_PUSH, 3 * ORBIT_PUSH);
        changed = 1;
    }
    for (k = 0; k < 4u; k++)
        if (in.enc[EN_K1 + k]) {
            uint32_t id = page_value(k);
            if (id == V_NONE)
                continue;
            if (id == V_SPAT) {           /* the step cursor goes round: past the track's last step it is on the first */
                int32_t len = play.pat[play.pattern].len ? play.pat[play.pattern].len : 1;
                int32_t at = ((int32_t)app.cursor + in.enc[EN_K1 + k]) % len;
                val_set(id, (at < 0 ? at + len : at) + 1);
            } else if (id == V_FXFOR && !(play.mode & PM_SEQ)) {   /* (no looper: SOUND or ALL, a click apart) */
                val_set(id, in.enc[EN_K1 + k] > 0 ? (int32_t)SEQ_TRACKS : play.pattern);
            } else if (id >= V_FX1 && id <= V_FX3 ? !(id == V_FX1 && FX_INFO[app.fx_sel].types) :
                       app.page <= PG_LFO && VALUES[id].hi - VALUES[id].lo >= 99) {
                /* turned fast: two, three or four steps a click, 8 at a time at most (more would be a jump: src/fx.c) */
                int32_t n = in.enc[EN_K1 + k], far = n < 0 ? -n : n, ms = (int32_t)(hal_ms() - app.k_at[k]) / far, was = val_get(id);
                app.k_at[k] = hal_ms();
                if (far < 8) {
                    far *= ms < 25 ? 4 : ms < 45 ? 3 : ms < 80 ? 2 : 1;
                    n = n < 0 ? -(far > 8 ? 8 : far) : far > 8 ? 8 : far;
                    if (VALUES[id].sign && ((was < 0 && was + n > 0) || (was > 0 && was + n < 0)))
                        n = -was;             /* (the middle, as the sound came: it does not run past it) */
                }
                val_set(id, was + n);
            } else
                val_set(id, val_get(id) + in.enc[EN_K1 + k]);
            app.hot = (uint8_t)k;
            app.hot_until = hal_ms() + 700u;
            changed = 1;
        }
    if (changed)
        app_apply();
}

/* ------------------------------------------------------------------- draw --- */
/* KNOB k + 1 is being turned (or was a moment ago) */
static int hot(uint32_t k) { return app.hot == k && (int32_t)(app.hot_until - hal_ms()) > 0; }

/* value column c: a gauge (a signed value: from the middle) and its label; while its knob is turned the value instead */
static void draw_value(uint32_t c, uint32_t id)
{
    const value_t *d = &VALUES[id];
    char b[14];
    int32_t v = val_get(id), x = 8 + 58 * (int32_t)c, gw = 46;
    int32_t at, mid = (0 - d->lo) * gw / (d->hi - d->lo);
    const char *label = id >= V_FX1 && id <= V_FX3 ? FX_INFO[app.fx_sel].label[id - V_FX1] : d->label;
    int32_t hi = id == V_FX1 && FX_INFO[app.fx_sel].types ? 2 : id == V_FX2 && app.fx_sel == FX_FILTER ? 99 :
                 id == V_SPAT ? play.pat[play.pattern].len : d->hi;   /* (the step: of the track's length, full on its last) */
    uint16_t col = id >= V_FX1 && id <= V_FX3 && !fx_lit() ? C_GREY : KNOB_COL[c];   /* an effect that is off: dimmed */
    at = hi > d->lo ? clampi((v - d->lo) * gw / (hi - d->lo), 0, gw) : gw;
    val_text(id, b);
    {                                     /* a thin strip, the picture has the rest: the number in place of the name while turned */
        int said = (app.hot == c && (int32_t)(app.hot_until + 500u - hal_ms()) > 0) || (id == V_SLEN && seq_free()) || id == V_FXFOR ||
                   ((app.page == PG_EDIT || app.page == PG_ENV || app.page == PG_GLO) && (int32_t)(app.vals_until - hal_ms()) > 0);   /* (FREE, and whom an effect is for: always) */
        g_rect(x, 5, gw, 1, C_DARK);
        if (d->sign)
            g_rect(x + (at < mid ? at : mid), 4, (at < mid ? mid - at : at - mid) + 1, 3, col);
        else
            g_rect(x, 4, at + 1, 3, col);
        g_text(x, 12, said && id != V_FXFOR && g_text_w(&font_m, b) <= 50 ? &font_m : &font_s, said ? b : label, said ? col : C_GREY);
    }
}

/* top left of the picture: the operator SELECT picked; top right: its frequency against the note */
static void draw_op_title(void)
{
    char b[14];
    g_int(b, app.op + 1);
    g_text(g_text(8, 32, &font_s, "OP ", C_GREY), 32, &font_s, b, C_WHITE);
    if (app.page == PG_EDIT)              /* (its frequency is in the values above and in its shape) */
        return;
    b[0] = 'x';
    val_text(V_RATIO, b + 1);
    g_text_r(232, 32, &font_s, b + (op_bytes(app.base, app.op)[FP_MODE] != 0), C_GREY);
}

/* the picture of the sound: the output wrapped round a circle in the middle (silence: a plain
 * circle), the six operators round it on their orbits (orbits), OP 1 top left and on clockwise. A ring as wide as the operator's level: a carrier
 * white and tied to the centre, a modulator blue and tied to what it modulates, a silent one dark, the
 * operator that feeds itself with a green moon going round it (FEED: faster and closer the more). Inside each ring a dot that follows the operator's
 * envelope while notes sound. HOME: TONE's modulators are the blue rings; ATTACK and RELEASE are seen in how
 * the ring in the middle starts and stops moving (below). EDIT: the picked operator has a dial of its own: LEVEL white, DETUNE an orange mark. */
#define PIC_R 16                          /* the ring in the middle, at rest: small, the ties go past it */
#define PIC_AMP 9                         /* the wave's reach in and out of it */
#define PIC_PTS 120u
/* An operator's outline with its frequency in it: as many waves round it as it turns for one turn of an
 * operator at ratio 1, in hundredths (RATIO and FINE together: 300 is three lobes). A whole number closes; any
 * other cannot, so its waves flatten out towards the top, where the last would not meet the first: it does not
 * fit the others, which is how it sounds. `turn` rolls the waves round. */
static void draw_body(int32_t cx, int32_t cy, int32_t r, uint32_t freq100, uint32_t turn, uint16_t c)
{
    int32_t amp = r >= 10 ? 3 : 2, n = (int32_t)(freq100 > 1200u ? 12u : freq100 / 100u + 1u), seg = clampi(n * 10, 36, 120);
    int32_t k, x, y, px = 0, py = 0;
    uint32_t step = 0xFFFFFFFFu / (uint32_t)seg, wave = step / 100u * (freq100 > 1200u ? 1200u : freq100);
    if (freq100 < 100u) {                 /* slower than the note itself (RATIO 0.5): less than one wave, so less of a */
        for (k = 0; k < 8; k++) {         /* line: a round outline in eight dashes */
            int32_t q;
            for (q = 0; q <= 4; q++) {    /* (a dash: a sixteenth of the way round, in four steps; the angle may wrap) */
                g_polar(cx, cy, r, turn / 8u + (uint32_t)k * 0x20000000u + (uint32_t)q * 0x04000000u, &x, &y);
                if (q)
                    g_line(px, py, x, y, c);
                px = x;
                py = y;
            }
        }
        return;
    }
    for (k = 0; k <= seg; k++) {
        int32_t a = amp * 256, edge = k < seg - k ? k : seg - k;
        if (freq100 % 100u && edge < seg / 6)             /* (not whole: flat at the top, so nothing jumps there as it rolls) */
            a = a * edge / (seg / 6);
        g_polar(cx, cy, r + g_sin(wave * (uint32_t)k + turn) / 256 * a / 32768, step * (uint32_t)(k % seg), &x, &y);
        if (k)
            g_line(px, py, x, y, c);
        px = x;
        py = y;
    }
}

/* The inside of an operator's shape, out to rf of its r: the same waves, smaller (what sounds lights the shape up) */
static void draw_body_fill(int32_t cx, int32_t cy, int32_t r, int32_t rf, uint32_t freq100, uint32_t turn, uint16_t c)
{
    int32_t amp = (r >= 10 ? 3 : 2) * 16 * rf / r, seg = clampi((int32_t)(freq100 > 1200u ? 12u : freq100 / 100u + 1u) * 10, 36, 120), k;
    uint32_t step = 0xFFFFFFFFu / (uint32_t)seg, wave = step / 100u * (freq100 > 1200u ? 1200u : freq100);
    for (k = 0; k <= seg; k++) {
        int32_t a = amp * 64, edge = k < seg - k ? k : seg - k, at;
        uint32_t ph = step * (uint32_t)(k % seg);
        if (freq100 % 100u && edge < seg / 6)             /* (as the outline: flat at the top) */
            a = a * edge / (seg / 6);
        at = rf * 16 + 6 + (g_sin(wave * (uint32_t)k + turn) / 64 * a >> 15);   /* (1/16 px; the lines' own half width) */
        g_shape_to(g_sin(ph) * at >> 15, -(g_sin(ph + 0x40000000u) * at) >> 15);
    }
    g_shape_fill(cx, cy, c);
}

/* an operator's frequency, in hundredths of the note's: RATIO x (1 + FINE / 100), as the synth has it (RATIO 0 is a half) */
static uint32_t op_freq100(const uint8_t *o)
{
    return ((o[FP_FC] & 31u) ? (o[FP_FC] & 31u) * 100u : 50u) * (100u + o[FP_FF] % 100u) / 100u;
}

/* the ring in the middle: what comes out, HOME's and the looper's */
static void draw_sun(int32_t cy, uint16_t hear, uint16_t shape, int fixed)   /* fixed: in the colour hear, whatever is held or turned */
{
    static int16_t snap[SCOPE_N];
    uint32_t i, w = syn.scope_w, trig = 0;
    int32_t peak = 0;
    /* the centre: the scope's snapshot from a rising zero crossing, wrapped round the circle; the wave
     * fades to nothing at the seam so the loop closes */
    for (i = 0; i < SCOPE_N; i++) {
        snap[i] = syn.scope[(w + i) & (SCOPE_N - 1u)];
        if (snap[i] > peak)
            peak = snap[i];
        else if (-snap[i] > peak)
            peak = -snap[i];
    }
    for (i = 1; i < SCOPE_N - 2u * PIC_PTS; i++)
        if (snap[i - 1] < 0 && snap[i] >= 0) {
            trig = i;
            break;
        }
    /* The ring moves as much as the sound is loud, not as much as fits: its waves are measured against the
     * loudest the sound has lately been (a ceiling that sinks slowly). So a slow ATTACK is seen: a note hit
     * makes the ring wavy little by little; and the RELEASE: with the keys up the waves hold on as long as
     * the sound does, in orange, RELEASE's colour, and calm down into a circle. */
    {
        static int32_t ceiling = 3000;
        uint16_t c = fixed ? hear : !syn.any_held && peak > 900 ? (look.now == &LOOK_PLAIN || hot(3) ? KNOB_COL[3] : shape) : look.now == &LOOK_PLAIN || hot(2) ? KNOB_COL[2] : hear;
        ceiling -= ceiling / 256;
        if (peak > ceiling)
            ceiling = peak;
        if (ceiling < 2000)
            ceiling = 2000;
        {                                 /* (two lines three quarters of a pixel apart, a sixteenth of a pixel fine: 2 px, soft) */
            int32_t qx[2] = {0, 0}, qy[2] = {0, 0}, gx[2] = {0, 0}, gy[2] = {0, 0}, w2;
            for (i = 0; i <= PIC_PTS; i++) {
                uint32_t k = i % PIC_PTS, edge = k < PIC_PTS - k ? k : PIC_PTS - k, ph = (0xFFFFFFFFu / PIC_PTS) * k;
                int32_t a = snap[trig + 2u * k] * (PIC_AMP * 16) / ceiling, sn = g_sin(ph), cs = g_sin(ph + 0x40000000u);
                /* under a pixel it stays a circle, as it did when it was drawn on whole pixels: what is left of a
                 * sound that has died away must not keep the ring, and with it the screen, busy */
                a = a > 16 ? (a - 16) * 9 / 8 : a < -16 ? (a + 16) * 9 / 8 : 0;
                if (edge < 8u)
                    a = a * (int32_t)edge / 8;
                for (w2 = 0; w2 < 2; w2++) {
                    int32_t r = PIC_R * 16 + a - 6 + w2 * 12, x16 = PIC_CX * 16 + ((sn * r + 16384) >> 15), y16 = cy * 16 - ((cs * r + 16384) >> 15);
                    if (!i) {
                        gx[w2] = x16;
                        gy[w2] = y16;
                    } else if (i == PIC_PTS) {
                        x16 = gx[w2];
                        y16 = gy[w2];
                    }
                    if (i)
                        g_line16(qx[w2], qy[w2], x16, y16, c);
                    qx[w2] = x16;
                    qy[w2] = y16;
                }
            }
        }
    }
}

/* The orbits: each sound its own. An operator's orbit says its frequency: the lowest goes round close to the
 * middle, the highest far out, and operators of the same frequency (nearly: 3 %) share one. A fixed frequency is
 * the outermost. The plane they lie in is tilted, by the algorithm. All of it glides when a value is turned.
 * HOME's values are a thin strip: the orbits are higher there, and the operators larger */
#define GLIDE 200u
static int32_t glide_to(int32_t v, int32_t to, uint32_t dt)   /* a sixth of the way a frame; GLIDE: there */
{
    int32_t d = to - v;
    return dt >= GLIDE || (d > -(int32_t)GLIDE && d < (int32_t)GLIDE) ? to : v + d / (int32_t)GLIDE * (int32_t)dt;
}
static void orbits(uint8_t *p, uint32_t alg, int jump)
{
    uint32_t key[6], dist[6], n = 0, i, j, r, dt = hal_ms() - orb.t;
    int32_t b0 = 50, b1 = 76, a0 = 58, a1 = 96;   /* the innermost and the outermost */
    int32_t tilt = 0x0C000000 - (int32_t)(alg * 5u % 9u * 0x03000000u);   /* (neighbours in the list lie well apart) */
    orb.t = hal_ms();
    dt = app.still || dt > 500u ? GLIDE : dt > 64u ? 64u : dt;   /* (not drawn lately: at once) */
    orb.home = 1;
    orb.cy = SEQ_CY;
    if (jump)
        dt = GLIDE;                       /* (a new sound's orbits open out from the middle) */
    for (i = 0; i < 6u; i++) {
        const uint8_t *o = op_bytes(p, i);
        key[i] = o[FP_MODE] ? 1000000u : op_freq100(o);
        for (j = 0; j < n && (key[i] > dist[j] ? key[i] - dist[j] : dist[j] - key[i]) * 100u > 3u * dist[j]; j++)
            ;
        orb.first[i] = j == n;
        if (j == n)
            dist[n++] = key[i];
        key[i] = dist[j];
    }
    for (i = 0; i < 6u; i++) {
        for (r = 0, j = 0; j < n; j++)
            r += dist[j] < key[i];
        orb.a[i] = glide_to(orb.a[i], (n < 2u ? 80 : a0 + (a1 - a0) * (int32_t)r / (int32_t)(n - 1u)) * 256, dt);
        orb.b[i] = glide_to(orb.b[i], (n < 2u ? (b0 + b1) / 2 : b0 + (b1 - b0) * (int32_t)r / (int32_t)(n - 1u)) * 256, dt);
    }
    orb.tilt = (uint32_t)glide_to((int32_t)orb.tilt, tilt, dt);
}
/* a frame on: the push of ALGORITHM swings out and back, without a jump; left alone they go round, all at one
 * speed, so that none runs into another, and at a touch back to their places, the shorter way */
static void orbits_turn(int alone)
{
    app.swing = (int32_t)((uint32_t)app.swing + (uint32_t)app.push);   /* (turned on and on they go all the way round) */
    app.push = clampi(app.push / 4 * 3 - app.swing / 24, -3 * ORBIT_PUSH, 3 * ORBIT_PUSH);
    if (app.swing / 64 > -0x8000 && app.swing / 64 < 0x8000 && app.push / 64 > -0x8000 && app.push / 64 < 0x8000)
        app.swing = app.push = 0;
    if (alone)
        orb.turn += 0x00280000u;              /* (a turn in about 55 s) */
    else
        orb.turn -= (uint32_t)((int32_t)orb.turn / 6);
}
/* a place on operator i's orbit: the phase from the top, clockwise; in: how far the sound has arrived (0..256) */
static void orbit_at16(uint32_t i, uint32_t ph, int32_t in, int32_t out, int32_t *x, int32_t *y)   /* out: and so far outside it; sixteenths of a pixel */
{
    int32_t u = g_sin(ph) * (orb.a[i] * in / 4096 + out) / 32768, v = -(g_sin(ph + 0x40000000u) * (orb.b[i] * in / 4096 + out) / 32768);
    int32_t c = g_sin(orb.tilt + 0x40000000u), s = g_sin(orb.tilt);
    *x = PIC_CX * 16 + (u * c - v * s) / 32768;
    *y = orb.cy * 16 + (u * s + v * c) / 32768;
}
static void orbit_at(uint32_t i, uint32_t ph, int32_t in, int32_t out, int32_t *x, int32_t *y)
{
    orbit_at16(i, ph, in, out, x, y);
    *x = (*x + 8) >> 4;
    *y = (*y + 8) >> 4;
}

/* Operator i's orbit, all the way round in 120 pieces, swinging as far as swing is loud: orbit_at16 and look_swing
 * for all of its places at once (no division, the sines from a table made once) */
#define ORBIT_PTS 120u
static void draw_orbit(uint32_t i, int32_t in, int32_t swing, uint16_t col)
{
    static int16_t sine[ORBIT_PTS];
    static uint8_t made;
    const look_t *l = look.now;
    int32_t c = g_sin(orb.tilt + 0x40000000u) >> 3, s = g_sin(orb.tilt) >> 3;   /* (Q12) */
    int32_t a = orb.a[i] * in / 4096, b = orb.b[i] * in / 4096, far = 0, x, y, px = 0, py = 0;
    uint32_t j, w = 0, on;
    if (!made)
        for (made = 1, j = 0; j < ORBIT_PTS; j++)
            sine[j] = (int16_t)g_sin(j * 35791394u);
    if (l->wave && swing > 0)             /* (look_swing: the string's place now; the waves along it are in the sines) */
        far = g_sin(look.ph) / 256 * l->far * swing / 4096;
    on = far && l->wave > 6u ? 1u : 2u;   /* (half as many at rest and for long waves: an eighth of a pixel off at most) */
    for (j = 0; j <= ORBIT_PTS; j += on) {
        uint32_t k = j == ORBIT_PTS ? 0 : j, q = k + ORBIT_PTS / 4u;
        int32_t out = far * (sine[w] >> 5) >> 11, u, v;
        u = sine[k] * (a + out) >> 13;    /* (1/16 px, Q2) */
        v = -(sine[q >= ORBIT_PTS ? q - ORBIT_PTS : q] * (b + out)) >> 13;
        x = PIC_CX * 16 + ((u * c - v * s) >> 14);
        y = orb.cy * 16 + ((u * s + v * c) >> 14);
        if (j)
            g_line16(px, py, x, y, col);
        px = x;
        py = y;
        w += l->wave * on;                /* (only where it swings) */
        if (w >= ORBIT_PTS)
            w -= ORBIT_PTS;
    }
}

/* On HOME the planets, tails and rings often move over the same orbits for many frames.
 * Keep just the lit pixels below the knob strip, before drawing anything that moves.
 * Only collect them on the second identical frame so a glide never pays for a scan. */
static void draw_orbits(int32_t in, uint16_t hear)
{
    static struct { uint16_t at, colour; } pixels[6144];
    static struct orbit_key {
        int32_t a[6], b[6];
        uint32_t tilt;
        uint16_t colour;
        uint8_t first[6];
    } last;
    static uint32_t count;
    uint32_t i, j;
    int collect = 0;
    if (app.page == PG_HOME && in == 256 && !look.now->wave) {
        struct orbit_key key;
        memcpy(key.a, orb.a, sizeof key.a);
        memcpy(key.b, orb.b, sizeof key.b);
        memcpy(key.first, orb.first, sizeof key.first);
        key.tilt = orb.tilt;
        key.colour = look.now == &LOOK_PLAIN ? C_ORBIT : look_dim(hear, 4);
        if (memcmp(&key, &last, sizeof key)) {
            last = key;
            count = 0;
        } else if (!count) {
            collect = 1;
        } else if (count <= sizeof pixels / sizeof pixels[0]) {
            for (i = 0; i < count; i++)
                fb[pixels[i].at] = pixels[i].colour;
            return;
        }
    }
    for (i = 0; i < 6u; i++) {
        int32_t loud = 0, swing;
        if (!orb.first[i])
            continue;
        for (j = 0; j < 6u; j++)          /* (the operators on this orbit) */
            if (orb.a[j] == orb.a[i] && look.loud[j] > loud)
                loud = look.loud[j];
        swing = look.now->wave ? loud : 0;
        draw_orbit(i, in, swing, swing > 8 ? look_dim(hear, 4 + swing / 36) : look.now == &LOOK_PLAIN ? C_ORBIT : look_dim(hear, 4));
    }
    if (collect) {
        for (i = 32u * SCR_W; i < SCR_H * SCR_W; i++) {
            if (!fb[i])
                continue;
            if (count == sizeof pixels / sizeof pixels[0]) {
                count++;                  /* too many: redraw until the geometry changes */
                break;
            }
            pixels[count].at = (uint16_t)i;
            pixels[count++].colour = fb[i];
        }
    }
}

/* HOME and EDIT: the sound as a solar system. The operators go round the ring, each on the orbit of its frequency,
 * as large as it is loud: white the ones that are heard, blue the ones that shape them */
static void draw_sound(void)
{
    static uint32_t roll[6], beat[6], roll_t;   /* EDIT: how far each operator's waves have rolled (FINE), its second outline is out (DETUNE) */
    uint32_t roll_dt = hal_ms() - roll_t > 200u ? 0u : hal_ms() - roll_t;
    uint32_t hit = app.page == PG_HOME && app.kit ? syn.last_drum : 0;
    uint8_t *p = hit ? drum[hit] : app.base, m[6];
    uint32_t alg = p[FP_ALG] & 31u, car = carriers(alg), fbop = routes(alg, m), i, j;
    int32_t sx[6], sy[6], rad[6], x, y;
    /* PRESETS chose this sound a moment ago: how far it has arrived, 0..256 over 0.3 s, fast first */
    int32_t since = app.pre_t0 ? (int32_t)(hal_ms() - app.pre_t0) : 100000, in = since < 300 ? since * 256 / 300 : 256;
    in = 256 - (((256 - in) * (256 - in)) >> 8);
    if (since > 900)
        app.pre_t0 = 0;

    uint16_t hear, shape, tie;
    orbits(p, alg, in < 256);
    look_tick(app.kit ? drum[KICK] + FP_NAME : app.base + FP_NAME, hal_ms(), app.still);
    hear = look.now->hear;
    shape = look.now->shape;
    tie = look.now == &LOOK_PLAIN ? C_TIE : look_dim(shape, 8);
    draw_orbits(in, hear);
    if (look.now->halo && look.most > 8) {   /* a glow round the middle: three rings, wider and brighter as it gets loud */
        int32_t far = PIC_R + 6 + look.now->halo * look.most / 256 + g_sin(hal_ms() * 1717987u) / 10923;
        for (j = 0; j < 3u; j++)
            g_circle(PIC_CX, orb.cy, far - (int32_t)j * 4, look_dim(j & 1u ? hear : shape, look.most * (4 + (int32_t)j * 3) / 256));
    }
    for (j = 0; j < STRIKES; j++)         /* a bell: every note a ring that widens and fades */
        if (look.now->ring == 1u && look.strike[j]) {
            int32_t age = (int32_t)(hal_ms() - look.strike[j]);
            g_circle(PIC_CX, orb.cy, PIC_R + 4 + age / 18, look_dim(hear, 15 - age / 106));
            g_circle(PIC_CX, orb.cy, PIC_R + 2 + age / 24, look_dim(shape, 12 - age / 120));
        }
    roll_t = hal_ms();
    for (i = 0; i < 6u; i++) {            /* the ties first: the discs drawn after cut them off */
        int32_t lvl = op_bytes(p, i)[FP_OL];
        if (!((car >> i) & 1u))
            lvl = clampi(lvl + app.tone / 2, 0, 99);   /* (TONE moves the modulators: shown roughly) */
        /* OP 1 top left, the others after it; HOME left alone: they go round */
        {
            uint32_t at = (uint32_t)(i * 0x2AAAAAAAu - 0x15555555u) + orb.turn + (uint32_t)app.swing + look.turn + look_wow(hal_ms());
            orbit_at(i, at, in, look_hop(hal_ms()) + look_swing(at, look.loud[i]), &sx[i], &sy[i]);
            for (j = 1; look.now->tail && ((car >> i) & 1u) && j < 24u; j++) {   /* a tail along its orbit, as long as it is loud */
                int32_t a = look.loud[i] * 15 / 256 - (int32_t)j * 15 / 24;
                if (a <= 0)
                    break;
                orbit_at(i, at - j * look.now->tail * 1600000u, in, 0, &x, &y);
                g_disc(x, y, 1 + a / 5, look_dim(hear, a));
            }
        }
        rad[i] = 2 + lvl * lvl / 99 * lvl * (orb.home ? 16 : 12) / 9801;   /* 2 .. 14 px (HOME: 18), by the cube: the top of the range is where it is heard */
        rad[i] = 2 + (rad[i] - 2) * in / 256;
    }
    for (i = 0; i < 6u; i++)
        for (j = 0; j < 6u; j++)
            if (((m[i] >> j) & 1u) && j != i && in > 150)   /* (the ties once the operators are nearly there) */
                g_line(sx[j], sy[j], sx[i], sy[i], tie);
    for (i = 0; i < 6u; i++)
        if ((car >> i) & 1u)
            g_line(sx[i], sy[i], PIC_CX, orb.cy, C_DARK);
    for (i = 0; i < 6u; i++)              /* an electric piano: every note a ring round each tine */
        for (j = 0; look.now->ring == 2u && ((car >> i) & 1u) && j < STRIKES; j++)
            if (look.strike[j] && hal_ms() - look.strike[j] < 700u) {
                int32_t age = (int32_t)(hal_ms() - look.strike[j]);
                g_circle(sx[i], sy[i], rad[i] + 2 + age / 28, look_dim(hear, 15 - age / 46));
            }
    if (look.now->rays && look.loud[0] + look.loud[2] > 16) {   /* a trumpet: rays from the middle, long and short in turn */
        for (j = 0; j < 24u; j++) {
            int32_t len = look.now->rays * (look.loud[0] > look.loud[2] ? look.loud[0] : look.loud[2]) / 256, x1, y1;
            len = len * (16 + g_sin(look.ph + hal_ms() * 8589934u + j * 0x58000000u) / 4096) / (j & 1u ? 32 : 18);
            g_polar(PIC_CX, orb.cy, PIC_R + 6, j * 178956970u, &x, &y);
            g_polar(PIC_CX, orb.cy, PIC_R + 7 + len, j * 178956970u, &x1, &y1);
            g_line(x, y, x1, y1, j & 1u ? shape : hear);
        }
    }
    g_disc(PIC_CX, orb.cy, PIC_R + 4, C_BLACK);   /* (its waves may reach over the ties) */
    for (i = 0; i < 6u; i++) {
        int off = !hit && ((app.op_off >> i) & 1u), silent = off || !op_bytes(p, i)[FP_OL];
        uint16_t c = silent ? C_DARK : ((car >> i) & 1u) ? hear : shape;
        int32_t live = (syn.op_level[5u - i] >> 20) - 120;       /* the top ~45 dB of the envelope */
        int picked = app.page == PG_EDIT && i == app.op;         /* EDIT: the operator picked is larger, its line heavier */
        if (picked)
            rad[i] += 3;
        {                                 /* EDIT: the operators in the shape of their frequencies */
            const uint8_t *o = op_bytes(p, i);
            uint32_t freq100 = op_freq100(o);
            int32_t off100 = (int32_t)(freq100 % 100u), edit = app.page == PG_EDIT, shaped = !o[FP_MODE] && freq100 != 100u && rad[i] >= 5;
            if (freq100 < 100u)
                off100 -= 50;             /* (below 1 the half is the one that fits: an octave down) */
            else if (off100 > 50)
                off100 -= 100;            /* how far from a whole number, and to which side: -50 .. 50 */
            /* a whole number stands still (it repeats with the others); the further off, the faster the waves roll.
             * HOME shows the same shapes, at rest: the sound at a glance, nothing to adjust there */
            roll[i] = app.still || !edit ? 0u : roll[i] + roll_dt * (uint32_t)(off100 * 85900);   /* half way between: a wave on in a second */
            g_disc(sx[i], sy[i], rad[i] + (shaped ? 5 : 2) + (picked ? 2 : 0), C_BLACK);
            /* the picked one: two lines thick, three while RATIO, FINE or LEVEL is being turned */
            for (j = 0; j < (picked ? (hot(0) || hot(1) || hot(2)) ? 3u : 2u : 1u); j++) {
                if (shaped)
                    draw_body(sx[i], sy[i], rad[i] + (int32_t)j, freq100, roll[i], c);
                else
                    g_circle(sx[i], sy[i], rad[i] + (int32_t)j, c);
            }
            /* DETUNE: a little flat or sharp, the operator is not quite where the others are: a second outline of
             * it slides out to that side and back (left: flat), further and quicker the more it is detuned, as
             * the sound swells and thins when two notes are nearly the same. The picked one's is orange. */
            if (app.page == PG_EDIT && (o[FP_DET] & 15u) != 7u) {
                int32_t dt = (int32_t)(o[FP_DET] & 15) - 7, far = dt < 0 ? -dt : dt, out;
                beat[i] = app.still ? 0x40000000u : beat[i] + roll_dt * (uint32_t)far * 1227133u;   /* 7: twice a second */
                out = (1 + far) * (32768 + g_sin(beat[i])) / 65536 + 1;
                for (j = 0; j < (picked && hot(3) ? 2u : 1u); j++) {   /* (in the operator's own shape) */
                    if (shaped)
                        draw_body(sx[i] + (dt < 0 ? -out : out), sy[i], rad[i] + (int32_t)j, freq100, roll[i], picked ? KNOB_COL[3] : C_DARK);
                    else
                        g_circle(sx[i] + (dt < 0 ? -out : out), sy[i], rad[i] + (int32_t)j, picked ? KNOB_COL[3] : C_DARK);
                }
            }
            if (live > 0 && !silent) {    /* sounding: it fills from the middle as far as it is loud, in its own shape */
                int32_t rf = clampi(live * rad[i] / 96, 1, rad[i]);   /* at full level right out to its line */
                if (shaped && freq100 >= 100u && rf >= 3)
                    draw_body_fill(sx[i], sy[i], rad[i], rf, freq100, roll[i], c);
                else
                    g_disc(sx[i], sy[i], rf, c);
            }
        }
        if (app.page == PG_HOME && hot(0) && !silent && !((car >> i) & 1u))   /* TONE: the modulators stand out */
            g_circle(sx[i], sy[i], rad[i] + 1, c);
        if (off) {                        /* switched off: struck through */
            g_line(sx[i] - rad[i] + 1, sy[i] + rad[i] - 1, sx[i] + rad[i] - 1, sy[i] - rad[i] + 1, C_GREY);
        }
        if (i == fbop && (p[FP_FB] & 7u)) {           /* FEED: the operator that feeds itself has a moon (green): */
            static uint32_t moon, last;               /* the more feedback, the faster and the closer it goes round, */
            uint32_t fbk = p[FP_FB] & 7u, now = hal_ms(), dt = now - last > 200u ? 0u : now - last, t;   /* from 5 on with a trail */
            int32_t mx, my, orbit = rad[i] + 9 - (int32_t)fbk / 2, big = app.page == PG_HOME && hot(1);
            last = now;
            moon = app.still ? 0u : moon + dt * (1073742u + (fbk - 1u) * 1245540u);   /* a turn in 4 s .. half a second */
            for (t = fbk >= 5u ? fbk - 3u : 0u; t > 0u; t--) {
                g_polar(sx[i], sy[i], orbit, moon - t * 0x06000000u, &mx, &my);
                g_disc(mx, my, 1, RGB(70 - t * 12, 220 - t * 40, 130 - t * 24));
            }
            g_polar(sx[i], sy[i], orbit, moon, &mx, &my);
            g_disc(mx, my, big ? 4 : 3, C_BLACK);
            g_disc(mx, my, big ? 3 : 2, KNOB_COL[1]);
        }
    }

    draw_sun(orb.cy, hear, shape, 0);
    if (since < 800) {                    /* the place's number in the ring while the sound arrives, then fading */
        char nb[8];
        g_int(nb, voice_number());
        g_text_mid(PIC_CX, orb.cy, voice_number() < 100 ? &font_m : &font_s, nb, since < 550 ? C_WHITE : since < 680 ? C_GREY : C_DARK);
    }
    if (app.page == PG_EDIT)
        draw_op_title();
}

/* a state that changes what the keys do, top right, its right edge at xr: its word, and a light before it, full or
 * (hollow) a ring. Returns where the next one ends */
static int32_t draw_state(int32_t xr, const char *w, uint16_t c, int hollow)
{
    g_text_r(xr, 32, &font_s, w, c);
    xr -= g_text_w(&font_s, w) + 9;
    if (hollow)
        g_circle(xr, 36, 3, c);
    else
        g_disc(xr, 36, 3, c);
    return xr - 12;
}

/* ARP's picture: its notes on a spiral round the sun, from the lowest at the top clockwise and outwards, once round an octave:
 * so the same note an octave up stands right outside it, and a chord has its own shape. The instrument's colour, the octaves
 * added (OCT) in its other one, further out. From each note a tail along the spiral the way it goes on (MODE; RAND: both ways),
 * as long as GATE lets the note last; a note played twice in a row has a second ring.
 * RATE: the white dots round the sun, as many as notes to a beat; the one that is due is lit. A note is a small ring; while it
 * sounds it is full, its tail is bright, and a ring goes out as it is struck, as in the looper. No note yet: a hint */
#define ARP_IN 40                         /* how far out the lowest note is, ... */
#define ARP_OUT 76                        /* ... and the highest there can be */
static uint32_t arp_place(uint32_t n, uint32_t total)   /* the n-th note of a pass: which of them, from the lowest (arp_note, src/play.c) */
{
    switch (play.arp_mode) {
    case AM_DOWN: return total - 1u - n;
    case AM_INCL: return n < total ? n : 2u * total - 1u - n;
    case AM_EXCL: return n < total ? n : 2u * total - 2u - n;
    case AM_REPEAT: return n / 2u;
    default: return n;
    }
}
static void arp_beat(uint32_t step)       /* RATE's dots; step: how many notes were played (0: none) */
{
    static const uint8_t BEAT[6] = {1, 2, 3, 4, 6, 8};
    uint32_t n = BEAT[play.arp_rate % 6u], i;
    int32_t x, y;
    for (i = 0; i < n; i++) {
        int now = step && (step - 1u) % n == i;
        g_polar(PIC_CX, SEQ_CY, 30, i * 65536u / n << 16, &x, &y);
        g_disc(x, y, now || hot(2) ? 2 : 1, now || hot(2) ? C_WHITE : C_GREY);
    }
}
static uint32_t arp_loops(void) { return (play.mode & PM_SEQ) && play.playing && !play.open; }
static void arp_loop(void)                /* the loop plays under it: where that is, a green dot going round outside, as on SEQ; recording: red */
{
    int32_t x, y;
    if (!arp_loops())
        return;
    g_circle(PIC_CX, SEQ_CY, 86, C_ORBIT);
    g_polar(PIC_CX, SEQ_CY, 86, (uint32_t)((uint64_t)play.lpos * 65536u / (4u * play.bars * SEQ_BEAT)) << 16, &x, &y);
    g_disc(x, y, 3, app.rec == 1u ? C_RED : C_GREEN);
}
/* v 256ths of a semitone above the lowest note: its place, in sixteenths of a pixel; per: a semitone's way outwards, in them too */
static void arp_at(int32_t v, int32_t per, int32_t *x, int32_t *y)
{
    g_polar(PIC_CX * 16, SEQ_CY * 16, ARP_IN * 16 + v * per / 256, (uint32_t)v * (0xFFFFFFFFu / 3072u + 1u), x, y);
}
static void arp_line(int32_t from, int32_t to, int32_t per, uint16_t c)   /* along the spiral */
{
    int32_t n = (to > from ? to - from : from - to) / 96 + 1, i, x0, y0, x, y;
    arp_at(from, per, &x0, &y0);
    for (i = 1; i <= n; i++) {
        arp_at(from + (to - from) * i / n, per, &x, &y);
        g_line16(x0, y0, x, y, c);
        x0 = x;
        y0 = y;
    }
}
static void draw_arp(void)
{
    static uint8_t was[ARP_KEYS], was_n;   /* the last notes there were: shown faint while there are none */
    static uint32_t step, at;             /* the note played last, and when */
    uint8_t k[ARP_KEYS];
    uint32_t nk = play.nkeys, i, j, total, round, here, lo, hi, top, age;
    int32_t xr = 232, per, size, x, y;
    const look_t *l;
    uint16_t c, c2;
    char b[14];
    int ghost = 0, loops = (int)arp_loops();
    look_tick(app.kit ? drum[KICK] + FP_NAME : app.base + FP_NAME, hal_ms(), app.still);
    l = look.now;
    c = l->hear;
    c2 = l->shape;
    val_text(V_AMODE, b);                 /* top left: what it does, the values' names above do not say it */
    i = (uint32_t)g_text(8, 32, &font_s, b, C_WHITE) + 6u;
    val_text(V_ARATE, b);
    g_text((int32_t)i, 32, &font_s, b, C_GREY);
    /* HOLD (the keys collect notes): a light; LOOP (the notes go round, the keys play): a ring; stopped: orange, beside it */
    if (play.hold)
        xr = draw_state(xr, play.hold == 2u ? "LOOP" : "HOLD", C_WHITE, play.hold == 2u);
    if (play.arp_stop)
        draw_state(xr, "STOP", C_ORANGE, 0);
    if (play.step != step) {
        step = play.step;
        at = step ? hal_ms() | 1u : 0u;
    }
    age = at && !app.still ? hal_ms() - at : 9999u;
    if (nk > ARP_KEYS)
        nk = 0;
    memcpy(k, play.key, nk);
    if (nk) {
        memcpy(was, k, nk);
        was_n = (uint8_t)nk;
    } else {
        const char *hint = play.hold == 2u ? "NO NOTES" : play.hold ? "PRESS KEYS" : "HOLD KEYS";
        g_text(PIC_CX - g_text_w(&font_s, hint) / 2, 208, &font_s, hint, C_GREY);
        draw_sun(SEQ_CY, c, 0, 1);
        if (!was_n) {
            arp_beat(0);
            arp_loop();
            return;
        }
        nk = was_n;
        memcpy(k, was, nk);
        ghost = 1;
    }
    if (play.arp_mode != AM_ORDER)
        for (i = 1; i < nk; i++)
            for (j = i; j && k[j - 1] > k[j]; j--) {
                uint8_t t = k[j];
                k[j] = k[j - 1];
                k[j - 1] = t;
            }
    total = nk * play.arp_oct;
    lo = hi = k[0];
    for (i = 0; i < nk; i++) {
        lo = k[i] < lo ? k[i] : lo;
        hi = k[i] > hi ? k[i] : hi;
    }
    top = hi;
    hi += 12u * (play.arp_oct - 1u);
    round = play.arp_mode == AM_INCL || play.arp_mode == AM_REPEAT ? 2u * total : play.arp_mode == AM_EXCL && total > 1u ? 2u * total - 2u : total;
    here = play.arp_mode == AM_RANDOM ? play.arp_now % total : step ? arp_place((step - 1u) % round, total) : total;   /* the note played last */
    per = hi > lo ? (ARP_OUT - ARP_IN) * 16 / (int32_t)(hi - lo) : 0;   /* (two pixels a semitone at most: so OCT is seen to grow outwards) */
    per = per > 32 ? 32 : per;
    size = per >= 20 || hi - lo <= 12u ? 5 : per >= 15 ? 4 : 3;
#define ARP_V(at) ((int32_t)((uint32_t)k[(at) % nk] + 12u * ((at) / nk) - lo) * 256)
    if (hi > top)
        arp_line((int32_t)(top - lo) * 256, (int32_t)(hi - lo) * 256, per, ghost ? C_ORBIT : hot(1) ? KNOB_COL[1] : look_dim(c2, 6));
    arp_line(0, (int32_t)(top - lo) * 256, per, ghost ? C_ORBIT : look_dim(c, 6));
    for (i = 0; i < round; i++) {         /* the tails */
        uint32_t n = arp_place(i, total), lit = !ghost && n == here && play.nsound[ARP_T] && (play.arp_mode == AM_RANDOM || i == (step - 1u) % round);
        int32_t v = ARP_V(n), way = 0, t;
        uint16_t own = ghost ? C_GREY : hot(3) ? KNOB_COL[3] : hot(0) ? KNOB_COL[0] : look_dim(n < nk ? c : c2, lit ? 15 : 10);
        if (play.arp_mode == AM_RANDOM)
            way = 384;
        for (j = i + 1u; j < round && !way; j++)   /* to the next of another pitch */
            way = ARP_V(arp_place(j, total)) - v;
        for (j = i; j && !way; j--)       /* (the last: on the way it came) */
            way = v - ARP_V(arp_place(j - 1u, total));
        if (!way)                         /* (the only one) */
            way = 768;
        way = clampi(way, -768, 768);       /* (three semitones: not over the notes between) */
        t = way * play.arp_gate / 100;
        if (play.arp_mode == AM_RANDOM)
            arp_line(v, v - t, per, own);
        arp_line(v, v + t, per, own);
    }
    for (j = 0; j <= total; j++) {        /* the notes; the one played last over the others: with OCT two can stand on one place */
        i = j < total ? j : here;
        if (i >= total || (i == here && j < total))
            continue;
        uint16_t own = ghost ? C_DARK : i < nk ? c : hot(1) ? KNOB_COL[1] : c2;
        int now = !ghost && i == here && play.nsound[ARP_T], twice = play.arp_mode == AM_REPEAT || (play.arp_mode == AM_INCL && (!i || i == total - 1u));
        arp_at(ARP_V(i), per, &x, &y);
        x = (x + 8) >> 4;
        y = (y + 8) >> 4;
        if (!ghost && i == here && age < 600u)
            g_circle(x, y, size + 2 + (int32_t)age / 50, look_dim(own, 13 - (int32_t)age / 48));
        g_disc(x, y, size + (now ? 2 : 1), C_BLACK);
        if (now)
            g_disc(x, y, size + 1, own);
        else
            g_circle(x, y, size, own);
        if (twice && !now)
            g_circle(x, y, size - 2, own);
    }
#undef ARP_V
    if (!ghost)
        draw_sun(SEQ_CY, c, 0, 1);
    arp_beat(ghost ? 0u : loops ? play.arp_at : step);   /* (over the loop: its beat) */
    arp_loop();
}

/* SEQ's picture: the loop is once round the sun, however many bars it has; marks outside are where they begin. The picked track has
 * the wide place outside and its line goes with its melody: the higher a note, the further out. The others are small rings
 * inside; they change places gliding. Each in its instrument's colour (HOME's). A note is a small ring; while it sounds it is
 * full, sends a ring out as it is struck, and its track's line lights up and swings as that instrument's orbits do on HOME.
 * Where the loop is: one green hand over all of them (recording: red) */
#define SEQ_BIG 72                        /* the picked track's middle, ... */
#define SEQ_AMP 13                        /* ... and how far its highest and lowest note are from it */
#define SEQ_EDGE 91                       /* the hand's end and the bars' marks */
#define LINE_N 256u
static struct {
    int32_t r[SEQ_TRACKS], amp[SEQ_TRACKS], r0[SEQ_TRACKS], amp0[SEQ_TRACKS];   /* how far out each track is, how much of its melody is seen (1/16 px); where they came from */
    int16_t line[SEQ_TRACKS][LINE_N];     /* the melody round the loop, -256 .. 256 */
    uint32_t t0, seen;
    uint8_t pick;
} orbit;
/* each track as it is seen: its colour, how loud it is (0..256), when and at which step it last struck a note */
static struct { const look_t *look; uint32_t step, at, was; int32_t loud; } rail[SEQ_TRACKS];
static uint32_t track_part(uint32_t t) { return t != play.pattern % SEQ_TRACKS && ((play.own >> t) & 1u) ? 1u + t : 0u; }   /* (as play_block) */
static const look_t *track_look(uint32_t t)
{
    uint32_t i;
    if (track_part(t))
        return trk[t].s.used ? look_of(trk[t].s.patch + FP_NAME) : 0;
    for (i = 0; i < play.pat[t].len && t != play.pattern % SEQ_TRACKS; i++)
        if (step_n(seq_step(t, i)))
            break;                        /* (never left, but with notes: it sounds as the keys do) */
    return t == play.pattern % SEQ_TRACKS || i < play.pat[t].len ? look_of(app.base + FP_NAME) : 0;   /* (nothing on it yet: grey) */
}
static uint16_t rail_dim(uint32_t t, int32_t a) { return look_dim(rail[t].look ? rail[t].look->hear : C_WHITE, a); }
static void rail_tick(void)
{
    uint32_t t, i, k;
    for (t = 0; t < SEQ_TRACKS; t++) {
        uint32_t part = track_part(t), now = play.playing && !play.open ? play.tstep[t] : 0u;
        int32_t lv = -0x7FFFFFFF;
        rail[t].look = track_look(t);
        for (i = 0; i < SYN_VOICES; i++)
            for (k = 0; k < 6u && syn.v[i].n.live && syn.v[i].part == part; k++)
                if (syn.v[i].n.op[k].level_in > lv)
                    lv = syn.v[i].n.op[k].level_in;
        lv = app.still || lv < 120 << 20 ? 0 : clampi(((lv >> 20) - 120) * 256 / 96, 0, 256);
        rail[t].loud += (lv - rail[t].loud) / (lv > rail[t].loud ? 1 : 3);
        if (now != rail[t].was && now && play.nsound[t] && step_n(seq_step(t, now - 1u))) {
            rail[t].step = now;
            rail[t].at = hal_ms() | 1u;
        }
        if (!now || (rail[t].at && !play.nsound[t] && hal_ms() - rail[t].at > 700u))
            rail[t].step = rail[t].at = 0;
        rail[t].was = now;
    }
}
static int32_t seq_top(const seq_step_t *st)   /* a chord: its highest note */
{
    int32_t v = 0;
    uint32_t i;
    for (i = 0; i < step_n(st) && i < 4u; i++)
        v = st->note[i] > v ? st->note[i] : v;
    return v;
}
/* track t's melody, as far as it is seen: held at each note, then gently over to the next. It moves there, so a note more or less does not make it jump */
static void seq_melody(uint32_t t, int snap)
{
    uint32_t len = play.pat[t].len ? play.pat[t].len : 1u, i, n = 0, a, b, first = 0;
    int32_t lo = 127, hi = 0, span, mid;
    for (i = 0; i < len; i++) {
        const seq_step_t *st = seq_step(t, i);
        if (step_n(st)) {
            int32_t v = seq_top(st);
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
            if (!n++)
                first = i;
        }
    }
    span = hi - lo < 7 ? 7 : hi - lo;     /* (a fifth at least: two notes near each other stay near) */
    mid = lo + hi;
    a = first;
    do {                                  /* from each note to the next, the last to the first */
        int32_t va = 0, vb = 0;
        uint32_t from, to, hold;
        for (b = a + 1u; n && b < a + len && !step_n(seq_step(t, b % len)); b++)
            ;
        if (n) {
            va = (2 * seq_top(seq_step(t, a % len)) - mid) * 256 / span;
            vb = (2 * seq_top(seq_step(t, b % len)) - mid) * 256 / span;
        } else {
            b = a + len;
        }
        from = a * LINE_N / len;
        to = b * LINE_N / len;
        hold = LINE_N * 6u / (len * 10u);
        if (hold > (to - from) * 45u / 100u)
            hold = (to - from) * 45u / 100u;
        for (i = from; i < to; i++) {
            int32_t q = i - from <= hold ? 0 : (int32_t)((i - from - hold) * 256u / (to - from - hold)), at, d;
            int16_t *l = &orbit.line[t][i % LINE_N];
            q = q * q * (768 - 2 * q) / 65536;
            at = va + (vb - va) * q / 256;
            d = at - *l;
            *l = (int16_t)(snap || (d < 4 && d > -4) ? at : *l + d / 3);
        }
        a = b;
    } while (n && a < first + len);
}
static void seq_tick(void)
{
    uint32_t t, pick = play.pattern % SEQ_TRACKS, now = hal_ms(), in = 0;
    int away = app.still || now - orbit.seen > 500u;   /* (not drawn lately: at once) */
    int32_t k;
    orbit.seen = now;
    if (pick != orbit.pick) {
        orbit.pick = (uint8_t)pick;
        orbit.t0 = now;
        memcpy(orbit.r0, orbit.r, sizeof orbit.r);
        memcpy(orbit.amp0, orbit.amp, sizeof orbit.amp);
    }
    k = away || now - orbit.t0 >= 340u ? 256 : (int32_t)(now - orbit.t0) * 256 / 340;
    if (k == 256)
        orbit.t0 = now - 340u;
    k = k * k * (768 - 2 * k) / 65536;    /* gently off and gently in */
    for (t = 0; t < SEQ_TRACKS; t++) {
        int32_t r = t == pick ? SEQ_BIG * 16 : (28 + 10 * (int32_t)in) * 16, amp = t == pick ? SEQ_AMP * 16 : 0, before = orbit.amp[t];
        in += t != pick;
        orbit.r[t] = k == 256 ? r : orbit.r0[t] + (r - orbit.r0[t]) * k / 256;
        orbit.amp[t] = k == 256 ? amp : orbit.amp0[t] + (amp - orbit.amp0[t]) * k / 256;
        if (orbit.amp[t])
            seq_melody(t, away || !before);
    }
}
/* where track t is at u (0..65535: how far through the loop), in 1/16 px */
static void seq_at(uint32_t t, uint32_t u, int32_t *x, int32_t *y)
{
    const look_t *l = rail[t].look;
    int32_t r = orbit.r[t];
    if (orbit.amp[t]) {
        uint32_t i = u * LINE_N >> 16, f = u * LINE_N & 0xFFFFu;
        int32_t a = orbit.line[t][i % LINE_N], b = orbit.line[t][(i + 1u) % LINE_N];
        r += (a * 256 + (b - a) * (int32_t)(f >> 8)) / 256 * orbit.amp[t] / 256;
    }
    if (l && l->wave && rail[t].loud > 8)   /* the line swings as its instrument's orbits (look_swing), at most three pixels */
        r += g_sin((u << 16) * (l->wave > 6u ? 6u : l->wave)) / 256 * (g_sin(hal_ms() * l->fast * 1073742u) / 256) / 128 *
             (l->far > 24u ? 24 : l->far) * rail[t].loud / 16384;
    g_polar(PIC_CX * 16, SEQ_CY * 16, r, u << 16, x, y);
}
/* the bars' marks (one bar: its beats, fainter; LENGTH, orange), and the hand */
static void seq_marks(void)
{
    uint32_t n = play.bars > 1u ? play.bars : 4u, i;
    int32_t x, y, x1, y1;
    for (i = 0; i < n && !seq_free(); i++) {
        uint32_t ph = i * (0xFFFFFFFFu / n + 1u);
        g_polar(PIC_CX * 16, SEQ_CY * 16, (SEQ_EDGE - 2) * 16, ph, &x, &y);
        g_polar(PIC_CX * 16, SEQ_CY * 16, (SEQ_EDGE + 2) * 16, ph, &x1, &y1);
        g_line16(x, y, x1, y1, hot(3) && (play.bars > 1u || !i) ? KNOB_COL[3] : play.bars > 1u || !i ? C_GREY : C_DARK);
    }
    if (play.playing && !play.open) {
        uint32_t ph = (uint32_t)((uint64_t)play.lpos * 65536u / (4u * play.bars * SEQ_BEAT)) << 16;
        uint16_t c = app.rec == 1u ? C_RED : C_GREEN;
        g_polar(PIC_CX * 16, SEQ_CY * 16, 27 * 16, ph, &x, &y);
        g_polar(PIC_CX * 16, SEQ_CY * 16, SEQ_EDGE * 16, ph, &x1, &y1);
        g_line16(x, y, x1, y1, look_dim(c, 6));
        g_disc((x1 + 8) >> 4, (y1 + 8) >> 4, 3, c);
    }
}
#define PX(v) (((v) + 8) >> 4)
/* the picked track's line and the others', at rest and as they sound */
static uint16_t rail_col(uint32_t t)
{
    if (t == play.pattern % SEQ_TRACKS)
        return hot(3) ? KNOB_COL[3] : rail_dim(t, 6 + rail[t].loud / 42);
    return !rail[t].look ? C_ORBIT : rail_dim(t, track_dark(t) ? 3 : 4 + rail[t].loud / 42);
}
/* LENGTH on FREE: no loop yet, so the ring is not closed. While its first recording runs, what was played so far lies
 * along it, closer and closer together, the green head at its end; REC closes it */
static void draw_free(void)
{
    uint32_t t, i, now = play.open ? play.opos / 64u : 0u, span = now > AUDIO_FS / 32u ? now : AUDIO_FS / 32u, pick = play.pattern % SEQ_TRACKS;
    int32_t x, y, px, py;
    /* in 64 samples: FREE_MAX of them times 60000 still fits 32 bits (no 64-bit multiply here: tools/check_fm1.py) */
#define FREE_U(a) ((a) * 60000u / span)   /* (65536: all the way round; at least two seconds) */
    for (t = 0; t < SEQ_TRACKS; t++) {
        uint16_t c = rail_col(t);
        seq_at(t, 0, &px, &py);
        for (i = 1; i <= 60u; i++) {
            seq_at(t, i * 1000u, &x, &y);
            g_line16(px, py, x, y, c);
            px = x;
            py = y;
        }
    }
    for (i = 0; i < take1.n && play.open; i++) {
        uint32_t a = take1.ev[i].at / 64u, b = take1.ev[i].held ? a + take1.ev[i].held / 64u : now, k, n;
        seq_at(pick, FREE_U(a), &px, &py);
        g_disc(PX(px), PX(py), 3, rail_dim(pick, 15));
        n = b > a ? (FREE_U(b) - FREE_U(a)) / 1000u + 1u : 0u;
        for (k = 1; k <= n; k++) {
            seq_at(pick, FREE_U(a) + (FREE_U(b) - FREE_U(a)) * k / n, &x, &y);
            g_line16(px, py, x, y, rail_dim(pick, 15));
            px = x;
            py = y;
        }
    }
    seq_at(pick, FREE_U(now), &x, &y);
    g_disc(PX(x), PX(y), 5, C_BLACK);
    g_disc(PX(x), PX(y), 4, play.open ? KNOB_COL[1] : rail_dim(pick, 15));
#undef FREE_U
}
/* a track's line, and on it its notes: the picked one's in full (each step, how long its notes last, the cursor), the
 * others' as small dots. A silent track is dark, its line dashed */
static void draw_track(uint32_t t)
{
    uint32_t len = play.pat[t].len ? play.pat[t].len : 1u, picked = t == play.pattern % SEQ_TRACKS, muted = track_dark(t), i;
    uint32_t seg = orbit.amp[t] ? 128u : 64u, small = len > 64u, every = len > 32u ? len / (4u * play.bars) : 1u;   /* (many steps: drawn smaller, of the empty ones the beats) */
    uint32_t age = rail[t].at ? hal_ms() - rail[t].at : 9999u;
    uint16_t c = rail_col(t);
    int32_t x, y, px, py, sx, sy;
    seq_at(t, 0, &sx, &sy);
    px = sx;
    py = sy;
    for (i = 1; i <= seg; i++) {
        if (i == seg) {
            x = sx;
            y = sy;
        } else {
            seq_at(t, i * 65536u / seg, &x, &y);
        }
        if (!muted || (i & (seg / 16u - 1u)) < seg / 32u)
            g_line16(px, py, x, y, c);
        px = x;
        py = y;
    }
    for (i = 0; i < len; i++) {
        const seq_step_t *st = seq_step(t, i);
        uint32_t u = i * 65536u / len, lit = rail[t].step == i + 1u && !muted, cursor = picked && i == app.cursor && (!play.playing || hot(0));   /* (STEP's place: to be changed, so not while it plays) */
        if (!picked && !step_n(st))
            continue;
        seq_at(t, u, &px, &py);
        x = PX(px);
        y = PX(py);
        if (lit && age < 600u)            /* struck: a ring goes out, as from the planets of an electric piano on HOME */
            g_circle(x, y, 4 + (int32_t)age / (picked ? 45 : 75), rail_dim(t, 13 - (int32_t)age / 48));
        if (!picked) {
            if (step_n(st) && !step_off(st))
                g_disc(x, y, lit ? 3 : 2, rail_dim(t, muted ? 4 : lit ? 15 : 8));
        } else if (step_off(st)) {
            g_disc(x, y, 4, C_BLACK);
            g_circle(x, y, 3, C_DARK);
        } else if (step_n(st)) {          /* a note, and how long it lasts on the way to the next step (GATE, white) */
            /* ... of as many steps as it lasts; the track's next note ends it at the latest */
            uint32_t k, l = step_len(st), room, reach, segs;
            int32_t hx, hy, r = (len > 32u ? 2 : 3) + (step_n(st) > 1u);
            c = muted ? C_DARK : hot(2) ? KNOB_COL[2] : rail_dim(t, lit ? 15 : 11);
            for (room = 1; room < l; room++) {
                const seq_step_t *nx = seq_step(t, (i + room) % len);
                if (step_n(nx) && !step_off(nx))
                    break;
            }
            reach = 65536u / len * l * play.seq_gate / 100u;
            if (reach > 65536u / len * room)
                reach = 65536u / len * room;
            segs = reach / 512u + 2u;     /* (as fine as the line it lies on) */
            for (k = 1; k <= segs; k++) {
                seq_at(t, (u + reach * k / segs) & 0xFFFFu, &hx, &hy);
                g_line16(px, py, hx, hy, c);
                px = hx;
                py = hy;
            }
            if (small || lit) {
                g_disc(x, y, lit ? r + 1 : r, rail_dim(t, muted ? 5 : lit ? 15 : 12));
            } else {                      /* (at rest: hollow, as the planets) */
                g_disc(x, y, r + 1, C_BLACK);
                g_circle(x, y, r, rail_dim(t, muted ? 5 : 15));
            }
        } else if (!every || !(i % every)) {
            g_disc(x, y, 1, rail_dim(t, 7));
        }
        if (cursor)
            g_circle(x, y, 7, app.rec ? C_RED : C_WHITE);
    }
}
#undef PX
static void draw_seq(void)
{
    uint32_t t;
    int32_t xr = 232;
    char b[4];
    look_tick(app.kit ? drum[KICK] + FP_NAME : app.base + FP_NAME, hal_ms(), app.still);
    rail_tick();
    seq_tick();
    seq_marks();
    if (seq_free())
        draw_free();
    else
        for (t = 0; t < SEQ_TRACKS; t++)
            draw_track(t);
    draw_sun(SEQ_CY, rail_dim(play.pattern % SEQ_TRACKS, 15), 0, 1);
    g_int(b, play.pattern + 1);           /* which track */
    g_text(g_text(8, 32, &font_s, "TRACK ", C_GREY), 32, &font_s, b, C_WHITE);
    /* top right: recording, a red light that beats (larger on the bar's first beat); STEP: hollow. And a silent track */
    if (app.rec) {
        const char *w = app.rec == 2u ? "STEP" : "REC";
        uint32_t at = play.lpos;
        int32_t beat = app.rec == 1u && play.playing && !play.open && at % SEQ_BEAT < SEQ_BEAT / 4u ? at / SEQ_BEAT % 4u ? 1 : 2 : 0;
        g_text_r(xr, 32, &font_s, w, C_RED);
        xr -= g_text_w(&font_s, w) + 9;
        if (app.rec == 2u)
            g_circle(xr, 36, 3, C_RED);
        else
            g_disc(xr, 36, 3 + beat, C_RED);
        xr -= 12;
    }
    if (track_dark(play.pattern))
        g_text_r(xr, 32, &font_s, "MUTE", C_GREY);
}

/* ENV's picture: the selected operator's envelope from left to right, up: how loud. A segment a knob in the knob's colour:
 * the attack up to the top (blue), the decay down to the sustain level (green), the sustain while the key is held (white),
 * the release after it (orange). The slower a stage the wider its segment. HOME's ring stays in the middle; the operator
 * itself, small and in the instrument's colour, goes along the curve where the newest note's envelope is; silent, it waits
 * at the start. The other operators' envelopes: thin and dark behind it. It never leaps: held, it goes along the sustain to
 * where the release begins; a key let go before that: it falls from where it is, off the curve, along a thin line to the
 * end; and as the next note begins at the start, the last one's planet stays where it was and fades. */
#define EV_X0 (26 * 16)                   /* (1/16 px) */
#define EV_W (188 * 16)
#define EV_BOT (192 * 16)                 /* silence, and how far up full level is */
#define EV_H (124 * 16)
typedef struct { int32_t x[6], y[6]; } env_way_t;   /* its corners (1/16 px) */
static int32_t env_y(uint32_t level) { return EV_BOT - (int32_t)(level % 100u) * EV_H / 99; }
static void env_way(env_way_t *w, const uint8_t *o)
{
    int32_t a = 99 - o[FP_R1] % 100, d = 99 - o[FP_R1 + 1] % 100, r = 99 - o[FP_R1 + 3] % 100;
    w->x[0] = EV_X0;                      /* each of attack, decay, release: a 32nd to a quarter of the way; the sustain: the rest */
    w->x[1] = w->x[0] + EV_W / 32 + a * (EV_W * 7 / 32) / 99;
    w->x[3] = w->x[1] + EV_W / 32 + d * (EV_W * 7 / 32) / 99;
    w->x[2] = (w->x[1] + w->x[3]) / 2;    /* (the decay by way of the level between its two steps: the sound's own bend) */
    w->x[5] = EV_X0 + EV_W;
    w->x[4] = w->x[5] - EV_W / 32 - r * (EV_W * 7 / 32) / 99;
    w->y[0] = EV_BOT;
    w->y[1] = env_y(o[FP_L1]);
    w->y[2] = env_y(o[FP_L1 + 1]);
    w->y[3] = w->y[4] = env_y(o[FP_L1 + 2]);
    w->y[5] = env_y(o[FP_L1 + 3]);
}
/* from corner k to the next, wide sixteenths of a pixel to either side */
static void env_line(const env_way_t *w, uint32_t k, int32_t wide, uint16_t c)
{
    int32_t dx = w->x[k + 1] - w->x[k], dy = w->y[k + 1] - w->y[k], o;
    int steep = (dy < 0 ? -dy : dy) > dx;
    for (o = -wide; o <= wide; o += 12)
        g_line16(w->x[k] + (steep ? o : 0), w->y[k] + (steep ? 0 : o), w->x[k + 1] + (steep ? o : 0), w->y[k + 1] + (steep ? 0 : o), c);
}
/* where operator op is on its curve w, as far along the stage's piece as its envelope is; false: silent. q: where it was
 * last, kept for each operator. fresh: that is not this note's way. 1: nothing is known of it (the page was not drawn just
 * before, or an older note is the newest again): held or let go long ago. 2: a new note: let go already, it was a short one */
typedef struct { int32_t x, y, fx, fy; uint32_t since; uint8_t st; } env_dot_t;
static int env_at(uint32_t op, const env_way_t *w, uint32_t fresh, env_dot_t *q)
{
    uint32_t st = syn.op_stage[5u - op], k, ms = hal_ms(), t;
    int32_t pr = syn.op_prog[5u - op];
    if (fresh) {
        k = fresh == 1u ? 4u : 1u;
        q->x = w->x[k], q->y = w->y[k], q->st = 4;
    }
    if (st != q->st) {
        q->since = fresh == 1u ? ms - 1000u : ms;
        if (st == 3u)                     /* let go: from here */
            q->fx = q->x, q->fy = q->y;
    }
    q->st = (uint8_t)st;
    t = ms - q->since > 500u ? 500u : ms - q->since;
    if (st >= 4u)
        return 0;
    if (st == 3u) {                       /* (a quarter of a second at least: with nothing left to fall, the envelope is there at once) */
        pr = pr > (int32_t)t * 255 / 250 ? (int32_t)t * 255 / 250 : pr;
        q->x = q->fx + (w->x[5] - q->fx) * pr / 255;
        q->y = q->fy + (w->y[5] - q->fy) * pr / 255;
        return 1;
    }
    k = st == 0u ? 0u : st == 2u ? 3u : pr < 128 ? 1u : 2u;
    if (st == 1u)
        pr = pr < 128 ? pr * 2 : (pr - 128) * 2;
    if (st == 2u)                         /* (half a second for the way) */
        pr = (int32_t)t * 255 / 500;
    q->x = w->x[k] + (w->x[k + 1] - w->x[k]) * pr / 255;
    q->y = w->y[k] + (w->y[k + 1] - w->y[k]) * pr / 255;
    return 1;
}
static void draw_env(void)
{
    static const uint8_t KNOB[5] = {0, 1, 1, 2, 3};
    static env_dot_t dot[6];
    static struct { int32_t x, y; uint32_t at; } gone;   /* the last note's planet, and since when */
    static uint32_t drawn, note, op;
    const uint32_t newest = syn.op_note;  /* (once: the audio may change it) */
    uint32_t fresh = hal_ms() - drawn > 200u || (int32_t)(newest - note) < 0 ? 1u : newest != note ? 2u : 0u;
    int on;
    env_way_t w;
    uint32_t i, k;
    int32_t x, y;
    uint32_t off = (app.op_off >> app.op) & 1u, car = carriers(app.base[FP_ALG] & 31u);
    uint16_t c;
    look_tick(app.kit ? drum[KICK] + FP_NAME : app.base + FP_NAME, hal_ms(), app.still);
    c = off ? C_GREY : (car >> app.op) & 1u ? look.now->hear : look.now->shape;
    g_rect(18, EV_BOT / 16, 205, 1, C_DARK);
    drawn = hal_ms();
    if (drawn - gone.at > 1000u || op != app.op)
        gone.at = drawn - 1000u;
    if (fresh == 2u && note && op == app.op && dot[op].st < 4u)
        gone.x = dot[op].x, gone.y = dot[op].y, gone.at = drawn;
    note = newest;
    op = app.op;
    for (i = 0; i < 6u; i++) {            /* (one that is off or has no level is not heard: not drawn) */
        env_way(&w, op_bytes(app.base, i));
        env_at(i, &w, fresh, &dot[i]);
        if (i != app.op && !((app.op_off >> i) & 1u) && op_bytes(app.base, i)[FP_OL])
            for (k = 0; k < 5u; k++)
                env_line(&w, k, 0, look_dim((car >> i) & 1u ? look.now->hear : look.now->shape, 4));
    }
    draw_sun(SEQ_CY, look.now->hear, 0, 1);
    env_way(&w, op_bytes(app.base, app.op));
    on = dot[app.op].st < 4u;
    x = on ? dot[app.op].x : EV_X0;
    y = on ? dot[app.op].y : EV_BOT;
    if (dot[app.op].st == 3u && (dot[app.op].fx != w.x[4] || dot[app.op].fy != w.y[4]))
        g_line16(dot[app.op].fx, dot[app.op].fy, w.x[5], w.y[5], C_DARK);
    for (k = 0; k < 5u; k++)              /* 2 px; the one whose knob is turned: 4 */
        env_line(&w, k, hot(KNOB[k]) ? 24 : 6, off ? C_GREY : KNOB_COL[KNOB[k]]);
    x = (x + 8) >> 4;
    y = (y + 8) >> 4;
    i = drawn - gone.at;
    if (i < 240u && on)
        g_disc((gone.x + 8) >> 4, (gone.y + 8) >> 4, 4, look_dim(c, 7 - (int32_t)(i / 80u) * 2));
    g_disc(x, y, 7, C_BLACK);
    if (on)
        g_disc(x, y, 5, c);
    else
        g_circle(x, y, 5, c);
    draw_op_title();
}

/* LFO's picture: its wave round the sun, turning past the planet at the top (blue: RATE), which it carries out and in: that
 * is now, what is left of it has happened. RATE: how fast, and how many waves fit round. SHAPE: the thin green line. PITCH
 * (white) and LEVEL (orange): the same wave, as far out and in as that depth; at 0 there is none. */
static int32_t lfo_wave(uint32_t shape, uint32_t ph, uint32_t cycle)   /* -256 .. 256 at phase ph (2^32 a cycle) */
{
    int32_t t = (int32_t)(ph >> 23);      /* 0..511 */
    switch (shape) {
    case 0: return t < 256 ? 2 * t - 256 : 767 - 2 * t;
    case 1: return 256 - t;
    case 2: return t - 256;
    case 3: return t < 256 ? 256 : -256;
    case 4: return g_sin(ph) >> 7;
    default: return (int32_t)((cycle * 2654435761u) >> 23) - 256;   /* a level a cycle */
    }
}
#define LFO_R (60 * 16)                   /* (1/16 px) */
#define LFO_FAR (25 * 16)
#define LFO_PTS 240
static void draw_lfo(void)
{
    static uint32_t last_ph, cycles;
    uint32_t shape = app.base[FP_LFW] % 6u, ph = syn.lfo.phase;
    int32_t dp = app.base[FP_LPMD] % 100, da = app.base[FP_LAMD] % 100, i, k, o, px[3][2] = {{0}}, py[3][2] = {{0}}, x, y;
    int32_t waves = 3 + app.base[FP_LFS] % 100 / 16;   /* 3 .. 9 */
    const uint16_t col[3] = {hot(1) ? C_GREEN : RGB(30, 96, 56), C_WHITE, C_ORANGE};
    const int32_t deep[3] = {99, dp, da};
    look_tick(app.kit ? drum[KICK] + FP_NAME : app.base + FP_NAME, hal_ms(), app.still);
    if (ph < last_ph)
        cycles++;                         /* (S&H: a new level each time round) */
    last_ph = ph;
    g_circle(PIC_CX, SEQ_CY, LFO_R / 16, C_DARK);
    for (i = -LFO_PTS / 2; i <= LFO_PTS / 2; i++) {   /* (from the bottom round to the bottom) */
        /* how far from now: whole waves, and the phase */
        int32_t q = i * waves * 65536 / LFO_PTS;
        uint32_t at = ph + ((uint32_t)q << 16), cyc = cycles + (uint32_t)((int32_t)((ph >> 16) + (uint32_t)q) >> 16);
        int32_t w = lfo_wave(shape, at, cyc);
        for (k = 0; k < 3; k++) {
            if (k && !deep[k])
                continue;
            for (o = 0; o < (k && hot((uint32_t)k + 1u) ? 2 : 1); o++) {
                g_polar(PIC_CX * 16, SEQ_CY * 16, LFO_R + w * LFO_FAR / 256 * deep[k] / 99 + o * 16, (uint32_t)(i * 65536 / LFO_PTS) << 16, &x, &y);
                if (i > -LFO_PTS / 2)
                    g_line16(px[k][o], py[k][o], x, y, k == 2 && dp == da && (i + LFO_PTS) / 6 % 2 ? C_WHITE : col[k]);   /* (as deep as PITCH: the two by turns) */
                px[k][o] = x;
                py[k][o] = y;
            }
        }
    }
    k = SEQ_CY - (LFO_R + lfo_wave(shape, ph, cycles) * LFO_FAR / 256) / 16;
    g_disc(PIC_CX, k, hot(0) ? 8 : 6, C_BLACK);
    g_disc(PIC_CX, k, hot(0) ? 6 : 4, C_BLUE);
    draw_sun(SEQ_CY, look.now->hear, 0, 1);
}

/* GLO's picture: a bar goes round the sun. TEMPO: the blue planet, a turn in four beats, its tail longer the faster it
 * is; the beats are marks on its orbit. SWING (green): the off-beats between them, later the more it swings. Round the
 * outside the keyboard, all twenty-seven keys, the middle one on top. TRANSP (orange): the keys from there to where it
 * is. GLIDE (white): a note on the keys that jumps or slides to the next one, its tail longer the slower it slides */
#define GLO_KEY 0x08D00000              /* a key on the ring: 12.4 degrees; a gap at the bottom */
#define GLO_R 52
static void draw_glo(void)
{
    static uint32_t ph;                   /* a turn: four beats (2^32 / 240000 a ms and BPM), added up: another TEMPO goes on from where it is */
    uint32_t gone = hal_ms() - app.glo_ms;
    int32_t x, y, x0, y0, k, tr = app.transpose;
    ph = app.still ? 0u : ph + (gone > 200u ? 200u : gone) * play.tempo * 17895u;
    look_tick(app.kit ? drum[KICK] + FP_NAME : app.base + FP_NAME, hal_ms(), app.still);
    for (k = -(NKEYS / 2); k <= NKEYS / 2; k++) {
        int32_t pc = (KEY_LOWEST + NKEYS / 2 + k) % 12, black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        int32_t on = k && ((tr > 0 && k > 0 && k <= tr) || (tr < 0 && k < 0 && k >= tr));
        uint32_t at = (uint32_t)(k * GLO_KEY);
        g_polar(PIC_CX * 16, SEQ_CY * 16, 74 * 16, at, &x, &y);
        g_polar(PIC_CX * 16, SEQ_CY * 16, (black ? 79 : 84) * 16, at, &x0, &y0);
        g_line16(x, y, x0, y0, on ? C_ORANGE : black ? RGB(84, 84, 90) : k ? RGB(150, 150, 156) : C_WHITE);
        if (k == tr) {
            g_polar(PIC_CX, SEQ_CY, 90, at, &x, &y);
            g_disc(x, y, hot(3) ? 4 : 3, C_ORANGE);
        }
    }
    g_circle(PIC_CX, SEQ_CY, GLO_R, C_DARK);
    for (k = 0; k < 4; k++) {             /* the beats, and the off-beat after each */
        g_polar(PIC_CX, SEQ_CY, GLO_R, (uint32_t)k << 30, &x, &y);
        g_disc(x, y, 4, C_BLACK);
        g_circle(x, y, k ? 2 : 3, C_GREY);
        g_polar(PIC_CX, SEQ_CY, GLO_R, ((uint32_t)k << 30) + (uint32_t)play.swing * 10737418u, &x, &y);
        g_disc(x, y, hot(1) ? 6 : 4, C_BLACK);
        g_disc(x, y, hot(1) ? 4 : 2, KNOB_COL[1]);
    }
    /* the note on the keys: at 0 it jumps, above it slides there in the time the sound takes (an octave: 5 ms .. 2 s).
     * The next one: the key played last or, the keys left alone, half an octave up and down, a bar half each: so it is
     * seen arriving late, or never */
    {
        uint32_t now = hal_ms();
        int32_t dt = (int32_t)(now - app.glo_ms), want, step, side;
        app.glo_ms = now;
        if (app.keys || (app.glo_key_ms && now - app.glo_key_ms < 3000u))
            want = app.glo_key * 256;
        else
            want = ph >> 31 ? -6 * 256 : 6 * 256;
        step = (dt < 0 ? 0 : dt > 200 ? 200 : dt) * 12 * 256 / (5 + app.glide * app.glide / 5);
        side = app.glo_pitch < want ? -1 : app.glo_pitch > want ? 1 : 0;
        if (!app.glide || app.still)
            app.glo_pitch = want;
        else if (app.glo_pitch < want)
            app.glo_pitch = app.glo_pitch + step > want ? want : app.glo_pitch + step;
        else
            app.glo_pitch = app.glo_pitch - step < want ? want : app.glo_pitch - step;
        for (k = app.glide / 5; k > 0 && side; k--) {
            g_polar(PIC_CX, SEQ_CY, 66, (uint32_t)(app.glo_pitch + side * k * 90) * (GLO_KEY / 256u), &x, &y);
            g_disc(x, y, 1, g_mix(C_BLACK, C_WHITE, (uint32_t)(15 - k * 14 / (app.glide / 5 + 1))));
        }
        g_polar(PIC_CX, SEQ_CY, 66, (uint32_t)app.glo_pitch * (GLO_KEY / 256u), &x, &y);
        g_disc(x, y, hot(2) ? 5 : 3, C_WHITE);
    }
    for (k = 15; k > 0; k--) {            /* TEMPO: 300 BPM a third of the way round */
        g_polar(PIC_CX, SEQ_CY, GLO_R, ph - (uint32_t)k * play.tempo * 318000u, &x, &y);
        g_disc(x, y, 1 + (15 - k) / 6, g_mix(C_BLACK, C_BLUE, (uint32_t)(15 - k)));
    }
    g_polar(PIC_CX, SEQ_CY, GLO_R, ph, &x, &y);
    g_disc(x, y, hot(0) ? 9 : 7, C_BLACK);
    g_disc(x, y, hot(0) ? 7 : 5, C_BLUE);
    draw_sun(SEQ_CY, look.now->hear, 0, 1);
    if ((app.buttons >> B_SEL) & 1u) {    /* SEL held, for whoever works on the firmware: how busy the audio keeps the processor (now, lately at most) */
        char b[40] = "LOAD ";
        uint32_t ld = hal_load();
        g_int(b + 5, (int32_t)(ld & 255u));
        strcat(b, " / ");
        g_int(b + strlen(b), (int32_t)(ld >> 8 & 255u));
        strcat(b, "   VOICES ");
        g_int(b + strlen(b), syn.limit ? syn.limit : SYN_VOICES);
        if (hal_c1_on())                  /* the second core is at work */
            strcat(b, "   2 CORES");
        g_text(8, 32, &font_s, b, C_DARK);
    }
}

/* FX's picture: HOME's planets, and what the effect does done to them. For a track's sound its operators, in the
 * instrument's colours; for ALL the four tracks, each a planet on an orbit of its own in its instrument's colour. An
 * effect that is off leaves them as they are. What a knob turns stands out in the knob's colour while it is turned.
 *   DISTORTION  orbits and planets get edges (GAIN: how deep; TONE: how sharp; LEVEL: how large the planets are)
 *   FILTER      a ring at the CUTOFF; what it takes away (TYPE) is dark; RESO: a second, white line, brighter the more
 *   PHASER      gaps in the orbits that sweep as the effect does (RATE, DEPTH), wider with the MIX
 *   CHORUS      a second set of planets and orbits, drifting (RATE, DEPTH), as bright as the MIX
 *   DELAY       copies behind every planet: how far apart TIME, how many REPEAT, how bright MIX
 *   REVERB      rings going out from the middle, as far as the DECAY, as bright as the MIX, in a room (TYPE)
 *   PUMP        (ALL) a kick is a ring out of the sun: it pulls the tracks' orbits in, but for a kit's, and they go back out
 *               as the sound does. DEPTH: how far in, a line; TIME: the way back, a point every 50 ms. No kick for a
 *               while: it shows how one would go */
typedef struct { int32_t x, y, r, loud; uint32_t at; uint16_t c, ring; } planet_t;
static uint16_t fx_hot(uint32_t k, uint16_t c) { return hot(k) ? KNOB_COL[k] : c; }
/* a wave with flat tops: a sine pushed against its ceiling (Q8) */
static int32_t fx_edge(uint32_t ph, int32_t push) { return clampi(g_sin(ph) / 128 * push / 16, -256, 256); }

#define FX_PTS 96u
static void fx_orbit(uint32_t i, uint16_t c, const uint8_t *p, uint32_t twin)
{
    uint32_t e = fx_lit() ? app.fx_sel : FX_N, k, pts = e == FX_DIST ? 2u * FX_PTS : FX_PTS;
    int32_t x, y, px = 0, py = 0, drift = twin ? g_sin(fx.ch_lfo) / 64 * p[1] / 100 : 0;
    uint32_t swept = 0;
    if (e == FX_PHASER) {                 /* the gaps: where the effect's own sweep stands */
        uint32_t t = (app.fx_all ? fx.all[0].ph_lfo : fx.own[0].ph_lfo) >> 16;
        t = t < 32768u ? t : 65535u - t;
        swept = app.still ? 0u : t * p[1] / 100u * 24000u;   /* (at most a fifth of the way round) */
    }
    for (k = 0; k <= pts; k++) {
        uint32_t ph = (k % pts) * (0xFFFFFFFFu / pts + 1u);
        int32_t out = 0;
        if (e == FX_DIST)
            out = fx_edge(ph * (9u + 2u * i), 16 + p[1]) * (4 + p[0] * 3 / 5) / 256;
        else if (twin)                    /* (its orbits lean to and fro against the first) */
            out = drift * (g_sin(ph * 2u + i * 0x30000000u) / 256) / 1024 + 16;
        orbit_at16(i, ph, 256, out, &x, &y);
        if (k) {
            uint32_t gap = (ph - swept - i * 0x0A000000u) & 0x3FFFFFFFu;   /* four to an orbit */
            if (e != FX_PHASER || gap > (4u + p[2]) * 3200000u)
                g_line16(px, py, x, y, c);
        }
        px = x;
        py = y;
    }
}
/* a planet: a ring, full from the middle as far as it is loud; with DISTORTION on, its edge in teeth */
static void fx_planet(const planet_t *q, const uint8_t *p)
{
    if (fx_lit() && app.fx_sel == FX_DIST && q->r >= 4) {
        int32_t tooth = 8 + p[0] * 40 / 100, px = 0, py = 0;
        uint32_t k;
        g_disc(q->x, q->y, q->r + 5, C_BLACK);
        g_disc(q->x, q->y, q->loud > 24 ? q->r - 1 : 0, q->c);
        for (k = 0; k <= 64u; k++) {
            uint32_t ph = (k & 63u) << 26;
            int32_t rr = q->r * 16 + fx_edge(ph * 8u, 16 + p[1]) * tooth / 256, x = q->x * 16 + g_sin(ph) * rr / 32768, y = q->y * 16 + g_sin(ph + 0x40000000u) * rr / 32768;
            if (k)
                g_line16(px, py, x, y, q->c);
            if (k && q->loud > 24)
                g_line16(q->x * 16, q->y * 16, x, y, q->c);
            px = x;
            py = y;
        }
        return;
    }
    g_disc(q->x, q->y, q->r + 2, C_BLACK);
    g_circle(q->x, q->y, q->r, q->c);
    if (q->loud > 8)
        g_disc(q->x, q->y, clampi(q->loud * q->r / 200, 1, q->r), q->c);
}

/* ALL's orbit i, pulled in towards the sun by down / 4096 */
static void pump_orbit(uint32_t i, int32_t down)
{
    int32_t a = (int32_t)(40u + 18u * (i & 3u)) * 256, b = (int32_t)(32u + 14u * (i & 3u)) * 256;
    orb.a[i] = a - (a - 30 * 256) / 256 * down / 16;
    orb.b[i] = b - (b - 26 * 256) / 256 * down / 16;
}
static void draw_fx(void)
{
    const uint8_t *p = fx_ps(), *ons = fx_ons();
    uint32_t e = app.fx_sel, on = fx_lit(), n = app.fx_all ? SEQ_TRACKS : 6u, i, k, twin = on && e == FX_CHORUS;
    uint32_t alg = app.base[FP_ALG] & 31u, car = carriers(alg);
    const look_t *l = look_of(app.base + FP_NAME);
    uint16_t main_c = app.fx_all ? C_WHITE : l->hear;
    int32_t cut = 0, x, y, down = 0;      /* down: how far PUMP has them in (4096: all the way) */
    uint32_t hit = 9999;                  /* ms since the kick */
    planet_t q[6];

    look_tick(app.kit ? drum[KICK] + FP_NAME : app.base + FP_NAME, hal_ms(), app.still);
    rail_tick();
    if (app.fx_all) {                     /* the tracks: four orbits, the start-up screen's */
        orb.t = hal_ms();
        orb.home = 1;
        orb.cy = 121;
        orb.tilt = 0x0B000000u;
        if (on && e == FX_PUMP) {
            static uint32_t kicks, at;    /* the last kick; none for 2 s: one for show, every 1.4 s */
            uint32_t now = hal_ms();
            if (kicks != fx.pump.kicks || now < at) {
                kicks = fx.pump.kicks;
                at = now;
            }
            hit = now - at;
            down = 4096 - fx.pump.g1;
            if (hit > 2000u) {
                hit = (hit - 2000u) % 1400u;
                down = p[0] * 4096 / 100 * fx_pump_down(hit * (AUDIO_FS / 100u) / (AUDIO_BLOCK * 10u), p[1]) / 256;
            }
            if (app.still)
                hit = 9999, down = 0;
        }
        for (i = 0; i < 6u; i++) {
            orb.a[i] = (int32_t)(40u + 18u * (i & 3u)) * 256;
            orb.b[i] = (int32_t)(32u + 14u * (i & 3u)) * 256;
            orb.first[i] = i < SEQ_TRACKS;
        }
    } else {
        orbits(app.base, alg, 0);
    }
    for (i = 0; i < n; i++) {
        q[i].at = app.fx_all ? i * 0x5A000000u + 0x20000000u : (uint32_t)(i * 0x2AAAAAAAu - 0x15555555u) + orb.turn + (uint32_t)app.swing;
        if (app.fx_all) {
            q[i].c = track_dark(i) || !rail[i].look ? C_DARK : rail[i].look->hear;
            q[i].ring = q[i].c == C_DARK ? C_ORBIT : look_dim(q[i].c, 6 + rail[i].loud / 64);
            q[i].r = 10;
            q[i].loud = q[i].c == C_DARK ? 0 : rail[i].loud;
        } else {
            int32_t lvl = op_bytes(app.base, i)[FP_OL], silent = ((app.op_off >> i) & 1u) || !lvl;
            q[i].c = silent ? C_DARK : (car >> i) & 1u ? l->hear : l->shape;
            q[i].ring = look_dim(l->hear, 5);
            q[i].r = 3 + lvl * lvl / 99 * lvl * 12 / 9801;
            q[i].loud = silent || app.still ? 0 : clampi(((syn.op_level[5u - i] >> 20) - 120) * 256 / 96, 0, 256);
        }
        if (on && e == FX_DIST)
            q[i].r = q[i].r * (50 + p[2] * 5 / 7) / 100;
        if (on && e == FX_PUMP && !(part_patch(track_part(i))[FP_ALG] & KIT_FLAG)) {
            int32_t len = (int32_t)fx_pump_len(p[1]), px = 0, py = 0;
            for (k = 0; k <= FX_PTS; k++) {   /* DEPTH: as far in as this */
                pump_orbit(i, p[0] * 4096 / 100);
                orbit_at16(i, k * (0xFFFFFFFFu / FX_PTS + 1u), 256, 0, &x, &y);
                if (k && (k & 1u))
                    g_line16(px, py, x, y, hot(0) ? KNOB_COL[0] : look_dim(q[i].c, 4));
                px = x;
                py = y;
            }
            for (k = 0; (int32_t)k < len; k += AUDIO_FS / AUDIO_BLOCK / 20u) {   /* TIME: a point every 50 ms */
                pump_orbit(i, p[0] * 4096 / 100 * fx_pump_down(k, p[1]) / 256);
                orbit_at(i, q[i].at, 256, 0, &x, &y);
                g_disc(x, y, hot(1) ? 2 : 1, hot(1) ? KNOB_COL[1] : look_dim(C_WHITE, 7));
            }
            pump_orbit(i, down);
            q[i].loud = q[i].loud * fx.pump.g1 / 4096;   /* (as it is heard: not when a kick is only shown) */
        }
        orbit_at(i, q[i].at, 256, 0, &q[i].x, &q[i].y);
    }
    if (on && e == FX_FILTER) {           /* what it takes away: dark */
        cut = 26 + (p[1] > 99 ? 99 : p[1]) * 78 / 99;
        for (i = 0; i < n; i++) {
            int32_t d = orb.a[i] / 256 - cut, gone = p[0] == 0 ? d : p[0] == 2 ? -d : (d < 0 ? -d : d) - 14;
            gone = clampi(15 - gone, 3, 15);
            q[i].c = look_dim(q[i].c, gone);
            q[i].ring = look_dim(q[i].ring, gone);
        }
    }
    if (on && e == FX_REVERB) {           /* the room, and what goes out in it */
        static const uint8_t RW[3] = {72, 110, 110}, RH[3] = {52, 72, 40};
        uint32_t ty = p[0] > 2 ? 2 : p[0];
        int32_t far = 24 + p[1] * 90 / 100, step = app.still ? 0 : (int32_t)(hal_ms() / 50u % 20u), w = RW[ty], h = RH[ty], sx, sy;
        for (k = 0; k < 6u; k++) {
            int32_t rr = PIC_R + 4 + (int32_t)k * 20 + step;
            if (rr < far)
                g_circle(PIC_CX, orb.cy, rr, look_dim(fx_hot(1, main_c), 2 + (3 + p[2] / 9) * (far - rr) / far));
        }
        for (sx = -1; sx <= 1; sx += 2)
            for (sy = -1; sy <= 1; sy += 2) {
                x = PIC_CX + sx * w;
                y = orb.cy + sy * h;
                g_rect(sx < 0 ? x : x - 13, y, 14, 1, KNOB_COL[0]);
                g_rect(x, sy < 0 ? y : y - 13, 1, 14, KNOB_COL[0]);
            }
    }
    for (i = 0; i < n; i++)
        if (orb.first[i]) {
            if (twin)
                fx_orbit(i, look_dim(fx_hot(1, q[i].c), 2 + p[2] / 12), p, 1);
            fx_orbit(i, on && e == FX_DIST ? fx_hot(hot(1) ? 1 : 0, q[i].ring) : on && e == FX_PHASER ? fx_hot(hot(1) ? 1 : 2, q[i].ring) : q[i].ring, p, 0);
        }
    if (cut) {                            /* the cutoff, a ring across the orbits; RESO a second line inside it */
        int32_t a = orb.a[0], b = orb.b[0];
        for (k = 0; k < 2u; k++) {
            orb.a[0] = (cut - (int32_t)k * 3) * 256;
            orb.b[0] = orb.a[0] * 4 / 5;
            if (!k || p[2] > 5)
                for (i = 0; i <= FX_PTS; i++) {
                    int32_t x1, y1;
                    orbit_at16(0, i * (0xFFFFFFFFu / FX_PTS + 1u), 256, 0, &x1, &y1);
                    if (i)
                        g_line16(x, y, x1, y1, k ? look_dim(C_WHITE, 2 + p[2] / 8) : KNOB_COL[1]);
                    x = x1;
                    y = y1;
                }
        }
        orb.a[0] = a;
        orb.b[0] = b;
    }
    if (on && e == FX_DELAY)              /* the echoes, the furthest behind first */
        for (i = 0; i < n; i++) {
            int32_t many = 2 + p[1] / 14;
            for (k = (uint32_t)many; k; k--) {
                int32_t a = (3 + p[2] / 8) * (many + 1 - (int32_t)k) / many, rr = q[i].r * (16 - (int32_t)k) / 16 - (int32_t)k / 2;
                orbit_at(i, q[i].at - k * (0x05000000u + p[0] * 1500000u), 256, 0, &x, &y);
                rr = rr < 1 ? 1 : rr;
                g_disc(x, y, rr + 1, C_BLACK);
                if (q[i].loud > 24)
                    g_disc(x, y, rr, look_dim(fx_hot(hot(0) ? 0 : 1, q[i].c), a));
                else
                    g_circle(x, y, rr, look_dim(fx_hot(hot(0) ? 0 : 1, q[i].c), a));
            }
        }
    for (i = 0; twin && i < n; i++) {     /* the copies, drifting ahead and behind */
        orbit_at(i, q[i].at + (uint32_t)(g_sin(fx.ch_lfo) * (int32_t)(p[1] * 60)) + 0x04000000u, 256, 2, &x, &y);
        g_disc(x, y, q[i].r + 1, C_BLACK);
        g_circle(x, y, q[i].r, look_dim(fx_hot(2, q[i].c), 3 + p[2] / 10));
    }
    for (i = 0; i < n; i++)
        fx_planet(&q[i], p);
    g_disc(PIC_CX, orb.cy, PIC_R + 4, C_BLACK);
    draw_sun(orb.cy, main_c, 0, 1);
    if (hit < 300u)                       /* PUMP: the kick */
        g_circle(PIC_CX, orb.cy, PIC_R + 2 + (int32_t)hit / 10, look_dim(C_WHITE, 15 - (int32_t)hit / 22));

    g_text(8, 32, &font_s, FX_INFO[e].name, on ? C_WHITE : C_GREY);
    g_text_r(232, 32, &font_s, on ? "ON" : "OFF", on ? C_GREEN : C_GREY);
    if (app.note && (int32_t)(app.note_until - hal_ms()) > 0)
        return;                           /* (the footer says something else for a moment) */
    for (i = 0; i < (app.fx_all ? FX_ALL_N : FX_N); i++) {   /* the chain, bottom left: full, the ones that are on; a ring round the picked one */
        g_disc(12 + (int32_t)i * 12, Y_FOOT + 4, ons[i] ? 3 : 1, ons[i] ? main_c : C_GREY);
        if (i == e)
            g_circle(12 + (int32_t)i * 12, Y_FOOT + 4, 5, C_WHITE);
    }
}

/* the start-up screen: an orrery, drawn as HOME and the looper are. HOME's ring opens in the middle; four tilted orbits
 * draw themselves round it, one after the other, each in an instrument's colour with a note on it. As its orbit closes
 * the note is struck: full for a moment, a ring goes out, and the orbit swings like a string and calms down. The notes
 * start in a line and wind out to their places, the inner ones faster, as planets do; the outermost has a moon. The
 * name comes up under them a letter at a time, then the version. t: 0 .. 1000 through it */
static void splash_at(uint32_t i, uint32_t ph, int32_t out, int32_t *x, int32_t *y)   /* a place on orbit i, out (1/16 px) outside it */
{
    static const uint8_t A[4] = {30, 46, 62, 80}, B[4] = {23, 34, 45, 57};
    int32_t u = g_sin(ph) * (A[i] * 16 + out) / 32768, v = -(g_sin(ph + 0x40000000u) * (B[i] * 16 + out) / 32768);
    int32_t c = g_sin(0x4B000000u), s = g_sin(0x0B000000u);   /* (leaning 15 degrees) */
    *x = PIC_CX * 16 + (u * c - v * s) / 32768;
    *y = 84 * 16 + (u * s + v * c) / 32768;
}
static void draw_splash(uint32_t t)
{
    static const char name[] = "orrery", ver[] = "v" ORRERY_VERSION;
    static const uint16_t WIND[4] = {2600, 1700, 1100, 650}, END[4] = {135, 690, 400, 870};   /* thousandths of a turn */
    static const uint16_t COL[4] = {RGB(255, 190, 90), RGB(255, 130, 170), RGB(126, 136, 255), RGB(255, 150, 70)};   /* electric piano, strings, pad, guitar */
    uint32_t e = 1000u - t, e3 = e * e / 1000u * e / 1000u, i, k, fade;  /* the notes: fast, then settling (cubic) */
    int32_t cx = PIC_CX, x, y, tx, r;
    char one[2] = {0, 0};
    for (i = 0; i < 4u; i++) {            /* the orbits */
        uint32_t from = 40u + i * 70u, drawn = t <= from ? 0u : t - from >= 200u ? 64u : (t - from) * 64u / 200u;
        uint32_t since = t > from + 200u ? t - from - 200u : 0u;
        int32_t calm = since && since < 400u ? (400 - (int32_t)since) * (400 - (int32_t)since) / 160 : 0, px = 0, py = 0;   /* 1000 .. 0 */
        for (k = 0; k <= drawn; k++) {
            uint32_t ph = (k & 63u) << 26;
            splash_at(i, ph, g_sin(ph * (5u + i)) / 512 * (g_sin(since * 0x02800000u + 0x40000000u) / 128) / 256 * calm / 1000 * 3 / 4, &x, &y);
            if (k)
                g_line16(px, py, x, y, look_dim(COL[i], 5 + calm / 125));
            px = x;
            py = y;
        }
    }
    for (i = 0; i < 4u; i++) {            /* the notes on them */
        uint32_t from = 40u + i * 70u, hit = from + 200u, at = 4294967u * ((END[i] + 1000u - WIND[i] * e3 / 1000u % 1000u) % 1000u);
        int32_t size = i == 3u ? 5 : 4;
        if (t <= from)
            continue;
        splash_at(i, at, 0, &x, &y);
        x = (x + 8) >> 4;
        y = (y + 8) >> 4;
        if (i == 3u) {                    /* the outermost one's moon: HOME's green point */
            int32_t mx, my;
            g_polar(x, y, 11, 4294967u * (t * 3u % 1000u), &mx, &my);
            g_disc(mx, my, 1, C_GREEN);
        }
        if (t >= hit && t - hit < 260u)
            g_circle(x, y, size + 2 + (int32_t)(t - hit) / 18, look_dim(COL[i], 13 - (int32_t)(t - hit) / 21));
        g_disc(x, y, size + 2, C_BLACK);
        if (t >= hit && t - hit < 160u)
            g_disc(x, y, size, COL[i]);
        else
            g_circle(x, y, size, COL[i]);
    }
    r = t < 140u ? (int32_t)t * 14 / 140 : 14;                            /* HOME's ring, two soft lines */
    g_circle(cx, 84, r, C_WHITE);
    g_circle(cx, 84, r - 1, C_WHITE);
    tx = cx - g_text_w(&font_l, name) / 2;
    for (i = 0; name[i]; i++) {                                       /* the name: a letter after the other */
        uint32_t from = 380u + i * 55u;
        fade = t <= from ? 0u : t - from >= 220u ? 255u : (t - from) * 255u / 220u;
        one[0] = name[i];
        g_text(tx, 164, &font_l, one, RGB(fade, fade, fade));
        tx += g_text_w(&font_l, one);
    }
    fade = t < 780u ? 0u : t > 960u ? 120u : (t - 780u) * 120u / 180u;
    g_text(cx - g_text_w(&font_s, ver) / 2, 204, &font_s, ver, RGB(fade, fade, fade + fade / 20u));
}

/* the battery, bottom right: an outline with up to three bars. Quiet (grey) while there is plenty; one bar
 * left: orange; none: red and blinking; a computer powering it: green, full */
static void draw_battery(void)
{
    uint32_t lv = app.usb_power ? 3u : app.battery, k;
    uint16_t c = app.usb_power ? C_GREEN : lv == 0u ? C_RED : lv == 1u ? C_ORANGE : C_GREY;
    int32_t x = 215, y = Y_FOOT + 1;
    if (!app.usb_power && lv == 0u && (hal_ms() / 500u) & 1u)
        return;                           /* (blinking) */
    g_rect(x, y, 15, 1, c);
    g_rect(x, y + 7, 15, 1, c);
    g_rect(x, y, 1, 8, c);
    g_rect(x + 14, y, 1, 8, c);
    g_rect(x + 15, y + 2, 2, 4, c);
    for (k = 0; k < lv; k++)
        g_rect(x + 2 + (int32_t)k * 4, y + 2, 3, 4, c);
}

static void app_draw(void)
{
    char b[24], *s;
    uint32_t i;
    g_clear(C_BLACK);
    if (syn.any_held || (play.nsound[0] | play.nsound[1] | play.nsound[2] | play.nsound[3] | play.nsound[ARP_T]))
        app.sounded = hal_ms();
    orbits_turn(app.page == PG_HOME && hal_ms() - app.touched > 20000u && hal_ms() - app.sounded > 20000u && !app.still);   /* 20 s alone and without a note: they go round, slowly */
    if ((int32_t)(app.boot_until - hal_ms()) > 0) {
        draw_splash(1000u - (app.boot_until - hal_ms()) * 1000u / SPLASH_MS);
        hal_present(fb);
        return;
    }
    for (i = 0; i < 4u; i++)
        if (page_value(i) != V_NONE)
            draw_value(i, page_value(i));
    if ((int32_t)(app.imp_until - hal_ms()) > 0) {           /* sounds just came from a computer */
        char a[16], b[8];
        uint32_t k;
        if (app.imp_msg == 0) {
            g_int(a, (int32_t)app.imp_n);
            g_text(PIC_CX - g_text_w(&font_s, app.imp_n == 1 ? "SOUND LOADED" : "SOUNDS LOADED") / 2, PIC_CY + 22, &font_s,
                   app.imp_n == 1 ? "SOUND LOADED" : "SOUNDS LOADED", C_GREEN);
            g_text(PIC_CX - g_text_w(&font_l, a) / 2, PIC_CY - 16, &font_l, a, C_WHITE);
            g_int(a, (int32_t)app.imp_lo + 1);
            if (app.imp_hi != app.imp_lo) {
                for (k = 0; a[k]; k++)
                    ;
                a[k++] = '-';
                g_int(b, (int32_t)app.imp_hi + 1);
                memcpy(a + k, b, 4);
                a[k + 4] = 0;
            }
            g_text(PIC_CX - g_text_w(&font_s, a) / 2, PIC_CY - 38, &font_s, a, C_GREY);
        } else {
            const char *m = app.imp_msg == 1 ? "LOAD FAILED" : app.imp_msg == 2 ? "NO FREE PLACE" : "FROM COMPUTER";
            g_text(PIC_CX - g_text_w(&font_m, m) / 2, PIC_CY - 8, &font_m, m, app.imp_msg == 3 ? C_GREEN : C_RED);
        }
    } else if ((int32_t)(app.low_until - hal_ms()) > 0) {    /* the battery just ran low */
        g_text(PIC_CX - g_text_w(&font_m, "LOW BATTERY") / 2, PIC_CY - 8, &font_m, "LOW BATTERY", C_RED);
    } else if ((int32_t)(app.oct_until - hal_ms()) > 0) {    /* OCT just pressed: the octave, large */
        char o[8];
        o[0] = app.octave > 0 ? '+' : 0;
        g_int(o + (app.octave > 0), app.octave);
        g_text(PIC_CX - g_text_w(&font_s, "OCTAVE") / 2, PIC_CY - 34, &font_s, "OCTAVE", C_GREY);
        g_text(PIC_CX - g_text_w(&font_l, o) / 2, PIC_CY - 12, &font_l, o, C_WHITE);
    } else if ((int32_t)(app.alg_until - hal_ms()) > 0)      /* ALGORITHM just turned: the sound's picture */
        draw_sound();
    else
        PAGES[app.page].picture();
    if (app.say_at && hal_ms() - app.say_at < 750u && !app.still) {   /* a state just changed by hand: large, for a moment */
        const font_t *f = app.page != PG_SEQ && app.page != PG_ARP && g_text_w(&font_l, app.say) <= 208 ? &font_l : &font_m;   /* (a long one, and over the loop or the notes: the middle size) */
        int32_t tw = g_text_w(f, app.say);
        int32_t cy = SEQ_CY;              /* (over the ring) */
        g_rect(PIC_CX - tw / 2 - 8, f == &font_l ? cy - 20 : cy - 13, tw + 16, f == &font_l ? 42 : 26, C_BLACK);
        g_text(PIC_CX - tw / 2, f == &font_l ? cy - 13 : cy - 6, f, app.say, app.say_col);
    }
    if (app.page == PG_SEQ && (int32_t)(app.seq_saved_until - hal_ms()) > 0) {   /* for a moment */
        g_text(8, Y_FOOT, &font_s, "SEQUENCE SAVED", C_GREEN);
        goto right;
    }
    i = 8;                                /* (which page it is, its picture and its button's light say) */
    if (app.page != PG_FX && (int32_t)(app.saved_until - hal_ms()) > 0)   /* (FX: the chain is there; the word is said large too) */
        i = (uint32_t)g_text((int32_t)i, Y_FOOT, &font_s, "SAVED", C_GREEN) + 8u;
    if (app.note && (int32_t)(app.note_until - hal_ms()) > 0)
        i = (uint32_t)g_text((int32_t)i, Y_FOOT, &font_s, app.note, C_ORANGE) + 8u;
    if (app.cmp && i == 8u)
        i = (uint32_t)g_text((int32_t)i, Y_FOOT, &font_s, "BEFORE", C_ORANGE) + 8u;
    if (app.page == PG_GLO && i == 8u)    /* what SELECT turns here */
        g_text(g_text(8, Y_FOOT, &font_s, "TOUCH ", C_GREY), Y_FOOT, &font_s, FEEL_NAME[touch_feel], C_WHITE);
right:
    if (app.voice < INSTR_N && PLAYED() && app.page != PG_FX && i == 8u)   /* the instrument's versions (ALGORITHM): a dot each, the one it is in full */
        for (i = 0; i < INSTR_VER; i++) {
            uint32_t on = i == app.voice % INSTR_VER;
            g_disc(12 + (int32_t)i * 10, Y_FOOT + 4, on ? 3 : 1, on ? look_of(app.base + FP_NAME)->hear : C_GREY);
        }
    if (app.page == PG_FX && app.fx_all) {   /* (ALL: no one sound's page) */
        g_text_r(208, Y_FOOT, &font_s, "ALL", C_WHITE);
        draw_battery();
        hal_present(fb);
        return;
    }
    g_int(b, voice_number());             /* "3 church": the number grey, the name in its colour */
    s = b + strlen(b);
    *s++ = 0;
    for (i = 0; i < 10u; i++)
        s[i] = (char)app.base[FP_NAME + i];
    for (i = 10; i && s[i - 1] == ' '; i--)
        ;
    s[i] = 0;
    {                                     /* (just picked: larger for a moment) */
        const font_t *f = PLAYED() && app.ver_t0 && (int32_t)(hal_ms() - app.ver_t0) < 1200 && !app.still ? &font_m : &font_s;
        if (f == &font_s)
            app.ver_t0 = 0;
        g_text_r(208, f == &font_s ? Y_FOOT : Y_FOOT - 3, f, s, look_of(app.base + FP_NAME)->hear);
        g_text_r(208 - g_text_w(f, s) - 7, Y_FOOT, &font_s, b, C_GREY);
    }
    draw_battery();
    hal_present(fb);
}

/* the loop holds something to play: a step with a note on any track (looked at five times a second) */
static uint32_t seq_holds(void)
{
    static uint32_t at, has;
    uint32_t now = hal_ms(), t, i;
    if (at && now - at < 200u)
        return has;
    at = now | 1u;
    has = 0;
    for (t = 0; t < SEQ_TRACKS && !has; t++)
        for (i = 0; i < play.pat[t].len && !has; i++)
            has = step_n(seq_step(t, i)) != 0u;
    return has;
}

/* the LEDs: the page's button; ARP and SEQ while on; PLAY and REC as the transport is; SEL while the thing
 * SELECT picked is on. The keys: the ones held, and the note the arpeggiator or the sequencer is playing, on
 * the key that plays it (an octave the keys do not reach: the same note's key in reach). On SEQ, stopped and
 * no key down: the steps that have notes */
/* something is not kept: the sound in the hands is not its place's any more (SAVE puts it there), or the loop should
 * have kept itself by now and could not (looked at five times a second). SAVE breathes then */
static uint32_t app_unsaved(void)
{
    static uint32_t at, is;
    uint32_t now = hal_ms();
    if (at && now - at < 200u)
        return is;
    at = now | 1u;
    is = app.cmp || hands_edited();
    is |= loop.pending && (loop.failed || now - loop.first > 2u * LOOP_LONGEST);   /* (no room for it, it does not go in, or a recording over USB holds it back) */
    return is;
}

/* a note as a key's light: the key that plays it, or the same note's key in reach */
static uint32_t key_light(int32_t note)
{
    int32_t key = note - KEY_LOWEST;
    while (key >= NKEYS)
        key -= 12;
    while (key < 0)
        key += 12;
    return 1u << key;
}

static void app_leds(void)
{
    uint32_t b = 1u << PAGES[app.page].button, k = app.keys, i;
    uint32_t mid_b = 0, mid_k = 0, breath_b = 0, t;
    /* a glow on every key and every button but PLAY and REC (whose red would say something), to find them in the dark */
    const uint32_t glow_b = ((1u << NB) - 1u) & ~(1u << B_PLAY | 1u << B_REC);
    for (i = 0; i < FX_ALL_N; i++)        /* FX: lit as long as any effect is on, whatever the page */
        if ((i < FX_N && fx.on[i]) | fx.all_on[i])
            b |= 1u << B_FX;
    if ((int32_t)(app.boot_until - hal_ms()) > 0) {   /* the start-up screen: a light runs up the keys, its tail fading */
        int32_t at = (int32_t)((SPLASH_MS - (app.boot_until - hal_ms())) * (NKEYS + 10u) / SPLASH_MS), d;
        uint32_t head = 0, mid = 0, glow = 0;
        for (i = 0; i < NKEYS; i++) {     /* behind the head: two lit, three at the mid level, five in the glow */
            d = at - 1 - (int32_t)i;
            if (d >= 0 && d < 2)
                head |= 1u << i;
            else if (d >= 2 && d < 5)
                mid |= 1u << i;
            else if (d >= 5 && d < 10)
                glow |= 1u << i;
        }
        hal_leds(0, head);
        hal_leds_more(0, mid, 0, glow, 0);
        return;
    }
    /* OCT- / OCT+: the side the octave is shifted to, brighter the further: one octave the mid level, two lit,
     * three lit and blinking */
    if (app.octave) {
        uint32_t bit = 1u << (app.octave < 0 ? B_OCTDN : B_OCTUP), far = (uint32_t)(app.octave < 0 ? -app.octave : app.octave);
        if (far == 1u)
            mid_b |= bit;
        else if (far == 2u || (hal_ms() / 200u) & 1u)
            b |= bit;
    }
    if (app_unsaved())                    /* SAVE breathes while there is something it would keep */
        breath_b |= 1u << B_SAVE;
    if (play.mode & PM_ARP) b |= 1u << B_ARP;
    if (play.mode & PM_SEQ) b |= 1u << B_SEQ;
    /* PLAY / STOP has two lights, a red and a green one. Green: it runs; dark for a blink before every beat, so
     * it comes on with the beat. Both together (amber) at the start of a bar: the loop's "one", found without
     * the screen. Red: it stands still and holds something to play: a loop recorded, or the arpeggiator stopped
     * with its notes. Green breathing: REC is waiting for the first key. Dark: nothing there */
    if ((play.mode & PM_SEQ) && play.playing) {
        uint32_t at = play.lpos % SEQ_BEAT;
        if (play.stop)                    /* it stops with the bar: red and green in turn */
            b |= 1u << (hal_ms() / 160u % 2u ? LED_PLAY_GREEN : B_PLAY);
        else if (at < SEQ_BEAT / 100u * 85u)
            b |= 1u << LED_PLAY_GREEN;
        if (!play.stop && !play.open && play.lpos / SEQ_BEAT % 4u == 0u && at < SEQ_BEAT / 4u) b |= 1u << B_PLAY;
    } else if ((play.mode & PM_ARP) && play.nkeys && !play.arp_stop) {
        uint32_t beat = (hal_ms() % 60000u) * play.tempo % 60000u;
        if (beat < 50000u) b |= 1u << LED_PLAY_GREEN;
    } else if ((play.mode & PM_SEQ) && app.rec == 1u) {
        b |= 1u << LED_PLAY_BREATH;
    } else if (((play.mode & PM_ARP) && play.arp_stop && play.nkeys) || ((play.mode & PM_SEQ) && seq_holds())) {
        b |= 1u << B_PLAY;
    }
    if (app.rec == 1u || (app.rec == 2u && (hal_ms() / 250u) & 1u)) b |= 1u << B_REC;   /* REC: lit; STEP: blinking */
    if ((app.page == PG_FX && fx_lit()) || (app.page == PG_ARP && play.hold == 1u) ||   /* (HOLD: the keys are its; LOOP: yours again, dark) */
        ((app.page == PG_EDIT || app.page == PG_ENV) && !((app.op_off >> app.op) & 1u)))
        b |= 1u << B_SEL;
    /* the keys: lit, the picked track's notes (the arpeggiator's); at the mid level, the other tracks' */
    for (t = 0; t <= ARP_T; t++)
        for (i = 0; i < play.nsound[t] && i < 4u; i++) {
            uint32_t bit = key_light((int32_t)play.sounding[t][i] - (part_kit(play.spart[t]) ? 0 : play.shift));
            if (t == ARP_T || t == play.pattern % SEQ_TRACKS)
                k |= bit;
            else
                mid_k |= bit;
        }
    if (app.page == PG_SEQ && !play.playing) {   /* SEQ, stopped: lit, the notes of the cursor's step on their keys (as
                                                  * recorded: the octave they were played in); at the mid level, every
                                                  * note the picked track has */
        static uint32_t at, all;
        const seq_step_t *st = seq_step(play.pattern, app.cursor);
        for (i = 0; i < step_n(st) && i < 4u && !step_off(st); i++)
            k |= key_light(st->note[i]);
        if (!at || hal_ms() - at > 200u) {
            at = hal_ms() | 1u;
            all = 0;
            for (t = 0; t < play.pat[play.pattern % SEQ_TRACKS].len; t++) {
                st = seq_step(play.pattern, t);
                for (i = 0; i < step_n(st) && i < 4u && !step_off(st); i++)
                    all |= key_light(st->note[i]);
            }
        }
        mid_k |= all;
    }
    if (app_track_keys()) {               /* SEL held: the tracks' keys, lit when it plays, at the mid level when silent, to and fro waiting for the bar */
        b |= 1u << B_SEL;
        k = mid_k = 0;
        for (t = 0; t < SEQ_TRACKS; t++)
            if (track_dark(t))
                mid_k |= 1u << TRACK_KEY[t];
            else
                k |= 1u << TRACK_KEY[t];
    }
    hal_leds(b, k);
    hal_leds_more(mid_b, mid_k & ~k, glow_b, (1u << NKEYS) - 1u, breath_b & ~b);   /* (the keys glow too) */
}

/* the processor running short (the audio above 85 % of its time): a note fewer may sound, and one more a
 * quarter of a second later if that was not enough; with room again (below 60 %) they come back one a second */
static void app_guard(void)
{
    static uint32_t last;
    uint32_t ld = hal_load() & 255u, now = hal_ms();
    if (!syn.limit)
        syn.limit = SYN_VOICES;
    if (ld > 85u && now - last > 250u && syn.limit > 4u) {
        syn.limit--;
        last = now;
    } else if (ld < 60u && now - last > 1000u && syn.limit < SYN_VOICES) {
        syn.limit++;
        last = now;
    }
}

static void app_tick(void)
{
    app_input();
    app_guard();
    loop_tick();
    keys_keep();
    app_leds();
    if (hal_ms() - app.drawn >= 22u) {    /* a frame every other tick (15 ms): about 30 a second; one that takes longer than a */
        uint32_t t0 = app.drawn = hal_ms();   /* tick is followed by the next at the next tick, not the one after */
        app_draw();
        app.draw_ms += hal_ms() - t0;     /* (SysEx 09 72: how long a frame takes) */
        app.draws++;
    }
}

static void app_audio(int32_t *out)
{
    uint32_t i;
    play_block();
    syn_render(out);
    for (i = 0; i < 2u * AUDIO_BLOCK; i++)
        if (out[i] > 1024 || out[i] < -1024) {   /* (-78 dB) */
            app.loud_ms = hal_ms();
            break;
        }
}
