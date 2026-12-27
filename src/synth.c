/* SPDX-License-Identifier: GPL-3.0-only */
/* The sound: six-operator FM patches, SYN_VOICES notes among them, on the FM core (third_party/felucca
 * fm6_core.c, a C port of msfa). Every note belongs to a part and sounds with that part's patch: part 0 is
 * what the keys play, the patch that is edited and shown; parts 1..SYN_TRACKS are the sequencer's tracks, each
 * with the patch it was given (syn_set_track). The main loop edits the patch and queues notes; the audio
 * context (syn_render) plays them. What crosses between the two: the note queue (one writer, one reader), and
 * the patches, copied under hal_lock. */
#define SYN_TRACKS 4
#define SYN_VOICES 12                     /* as the stock FM-1 (measured on one unit: six notes take a fifth of the
                                           * processor, the effects another fifth) */
#define SCOPE_N 512u

typedef struct {
    fm6_note_t n;
    uint8_t note, held, drum_id, drum_pitch;
    uint8_t part;                         /* whose patch it sounds with: 0 the keys', 1.. a track's */
    uint32_t born;
    uint8_t vel;                          /* how hard it was struck (for MIDI out, when a held note moves) */
    int32_t pitch;                        /* where the note's pitch is now: 1/16 semitone, Q8 (GLIDE moves it to the note) */
    int32_t rel_from[6];                  /* each envelope's level when the key was let go (for the screen) */
    int32_t lean;                         /* the pressure on its key, smoothed: 0 .. 127 << 8 */
    int32_t lean_g;                       /* ... how much louder that made it at the last block's end (Q12) */
    int16_t gap[2];                       /* how far under a press of 127 its modulators, its carriers started (256: an octave, 6 dB) */
} syn_voice_t;

static struct {
    uint8_t patch[FP_SIZE];               /* what the keys sound with (part 0): the edited patch with the macros applied */
    uint8_t press[128], press_all;        /* the pressure on the keys' notes (a key leant on, MIDI's aftertouch), on all of them (MIDI's channel pressure) */
    struct { uint8_t patch[FP_SIZE]; int32_t tone; fm6_lfo_t lfo; } track[SYN_TRACKS];   /* parts 1..: the tracks' sounds */
    uint8_t next[FP_SIZE];                /* another sound was chosen: what sounds once the notes of the one before are out */
    int32_t next_tone;
    volatile uint8_t cut;                 /* (syn_cut: blocks left of their fade; then next is the patch) */
    syn_voice_t v[SYN_VOICES];
    fm6_lfo_t lfo;
    int32_t tone;                         /* a level offset of the modulators, microsteps */
    uint32_t clock;
    volatile uint8_t q_w, q_r;
    struct { uint8_t note, vel; } q[32];
    uint32_t master;                      /* 0..1023 */
    uint32_t click_left, click_ph, click_inc;   /* the recording's click: samples of it left, its phase and pitch */
    uint8_t limit;                        /* how many notes may sound now: SYN_VOICES, fewer while the processor is short (app.c) */
    uint8_t glide;                        /* 0 off .. 99: the time a new note takes to arrive from the one before */
    int8_t tune;                          /* cents, -50 .. 50 */
    int32_t last_pitch;                   /* the pitch the newest note is heading for (the next one starts there) */
    uint8_t mono_vel[8];                  /* ... and how hard each was struck */
    uint8_t mono[8], mono_n;              /* GLIDE on: one note at a time; the keys held, the newest last */
    /* for the screen */
    volatile uint8_t last_drum;          /* latest foreground hit, including MIDI and sequencer */
    int16_t scope[SCOPE_N];
    uint32_t scope_w;
    int32_t op_level[6];                  /* the loudest sounding envelope per operator (the sixth first), Q24 log2 */
    /* the newest sounding note's envelopes, per operator (the sixth first): the stage (0 attack, 1 decay,
     * 2 held, 3 released, 4 none) and how far through it the envelope is (0..255) */
    uint8_t op_stage[6], op_prog[6];
    uint32_t op_note;                     /* ... and which note that is (its `born`; 0: none) */
    uint8_t any_held;                     /* a note is being held (else what sounds is ringing out) */
} syn;

/* the packed 128-byte voice -> the 155-byte patch (FP_*) */
static void syn_tidy(uint8_t *d);
static void syn_unpack(uint8_t *d, const uint8_t *s)
{
    uint32_t k, i;
    uint8_t *whole = d;
    for (k = 0; k < 6u; k++, d += FP_OP, s += 17) {
        for (i = 0; i < 11u; i++)
            d[i] = s[i] & 127u;           /* rates, levels, break point, depths */
        d[FP_LC] = s[11] & 3u;
        d[FP_RC] = (s[11] >> 2) & 3u;
        d[FP_RS] = s[12] & 7u;
        d[FP_DET] = (s[12] >> 3) & 15u;
        d[FP_AMS] = s[13] & 3u;
        d[FP_KVS] = (s[13] >> 2) & 7u;
        d[FP_OL] = s[14] & 127u;
        d[FP_MODE] = s[15] & 1u;
        d[FP_FC] = (s[15] >> 1) & 31u;
        d[FP_FF] = s[16] & 127u;
    }
    for (i = 0; i < 8u; i++)
        d[i] = s[i] & 127u;               /* pitch envelope: rates, levels (d is at FP_PR1 now) */
    d += 8;
    s += 8;
    d[0] = s[0] & 31u;                    /* algorithm */
    d[1] = s[1] & 7u;                     /* feedback */
    d[2] = (s[1] >> 3) & 1u;              /* oscillator key sync */
    d[3] = s[2] & 127u;                   /* LFO speed, delay, pitch depth, amplitude depth */
    d[4] = s[3] & 127u;
    d[5] = s[4] & 127u;
    d[6] = s[5] & 127u;
    d[7] = s[6] & 1u;                     /* LFO key sync */
    d[8] = (s[6] >> 1) & 7u;              /* LFO wave */
    d[9] = (s[6] >> 4) & 7u;              /* pitch modulation sensitivity */
    d[10] = s[7] & 127u;                  /* transpose */
    for (i = 0; i < 10u; i++)
        d[11 + i] = s[8 + i] & 127u;      /* name */
    syn_tidy(whole);                      /* every sound that comes in, the factory's too: one range for all of them */
}

/* the 155-byte patch -> the packed 128-byte voice (syn_unpack the other way) */
static void syn_pack(uint8_t *d, const uint8_t *s)
{
    uint32_t k, i;
    for (k = 0; k < 6u; k++, s += FP_OP, d += 17) {
        for (i = 0; i < 11u; i++)
            d[i] = s[i] & 127u;
        d[11] = (uint8_t)((s[FP_LC] & 3u) | (s[FP_RC] & 3u) << 2);
        d[12] = (uint8_t)((s[FP_RS] & 7u) | (s[FP_DET] & 15u) << 3);
        d[13] = (uint8_t)((s[FP_AMS] & 3u) | (s[FP_KVS] & 7u) << 2);
        d[14] = s[FP_OL] & 127u;
        d[15] = (uint8_t)((s[FP_MODE] & 1u) | (s[FP_FC] & 31u) << 1);
        d[16] = s[FP_FF] & 127u;
    }
    for (i = 0; i < 8u; i++)
        d[i] = s[i] & 127u;
    d += 8;
    s += 8;
    d[0] = s[0] & 31u;
    d[1] = (uint8_t)((s[1] & 7u) | (s[2] & 1u) << 3);
    d[2] = s[3] & 127u;
    d[3] = s[4] & 127u;
    d[4] = s[5] & 127u;
    d[5] = s[6] & 127u;
    d[6] = (uint8_t)((s[7] & 1u) | (s[8] & 7u) << 1 | (s[9] & 7u) << 4);
    d[7] = s[10] & 127u;
    for (i = 0; i < 10u; i++)
        d[8 + i] = s[11 + i] & 127u;
}

/* every value of a patch into the range a DX7 voice has. Every sound goes through here on its way in (syn_unpack),
 * the factory's bank too, which has values above 99 in places: so the bank, a place, a backup and what comes back
 * from one all hold the same, and a sound sent out and back is the same to the byte. A value out of range becomes
 * the one the engine played it as where there is one (it takes a fine, an LFO speed or depth and the pitch
 * envelope modulo 100, a rate above 99 as 99); a level or a depth above 99 is 99; the name: letters the screen has */
static void syn_tidy(uint8_t *d)
{
    uint32_t k, i;
    for (k = 0; k < 6u; k++, d += FP_OP) {
        for (i = 0; i < 11u; i++)
            if (d[i] > 99u)
                d[i] = 99;
        if (d[FP_DET] > 14u)
            d[FP_DET] = 14;
        if (d[FP_OL] > 99u)
            d[FP_OL] = 99;
        d[FP_FF] %= 100u;
    }
    for (i = 0; i < 8u; i++)              /* the pitch envelope */
        d[i] %= 100u;
    d += 8;
    for (i = 3; i < 7u; i++)
        d[i] %= 100u;                     /* LFO speed, delay, depths */
    if (d[8] > 5u)
        d[8] = 5;                         /* LFO wave */
    if (d[10] > 48u)
        d[10] = 48;                       /* transpose */
    for (i = 0; i < 10u; i++)
        if (d[11 + i] < 32u || d[11 + i] > 126u)
            d[11 + i] = ' ';
}

#include "kit.c"

static const uint8_t *part_patch(uint32_t part)
{
    return part ? syn.track[part - 1u].patch : syn.patch;
}
static int part_kit(uint32_t part) { return part_patch(part)[FP_ALG] & KIT_FLAG; }

/* the main loop: this patch sounds from the next block on (notes already sounding follow it) */
static void syn_set_patch(const uint8_t *p, int32_t tone)
{
    uint32_t s = hal_lock();
    if (syn.cut) {                        /* (a cut is under way: this is what comes after it) */
        memcpy(syn.next, p, FP_SIZE);
        syn.next_tone = tone;
    } else {
        memcpy(syn.patch, p, FP_SIZE);
        syn.tone = tone;
        fm6_lfo_reset(&syn.lfo, syn.patch);
    }
    hal_unlock(s);
}

/* the main loop: a track's sound (part 1..SYN_TRACKS): its notes sound with this patch from the next block on */
static void syn_set_track(uint32_t part, const uint8_t *p, int32_t tone)
{
    uint32_t s;
    if (part < 1u || part > SYN_TRACKS)
        return;
    s = hal_lock();
    memcpy(syn.track[part - 1u].patch, p, FP_SIZE);
    syn.track[part - 1u].tone = tone;
    fm6_lfo_reset(&syn.track[part - 1u].lfo, syn.track[part - 1u].patch);
    hal_unlock(s);
}

/* the main loop: another sound is about to be set (syn_set_patch follows). The keys' notes sounding are not
 * carried into it: operators in the middle of one sound, wired up as another, howl. They fade out within 6 ms
 * and end; a key still down sounds again when it is pressed again. The tracks' notes play on: they have
 * their own sounds */
static void syn_cut(void)
{
    uint32_t s = hal_lock();
    syn.last_drum = 0;
    if (!syn.cut) {
        memcpy(syn.next, syn.patch, FP_SIZE);
        syn.next_tone = syn.tone;
        syn.cut = 8;                      /* blocks: 6 ms */
    }
    hal_unlock(s);
}

/* the main loop: the held note `from` is `to` from now on (the octave or TRANSP changed under a held key):
 * its pitch moves at once, its envelopes go on as they are */
static void syn_move(uint32_t from, uint32_t to)
{
    uint32_t s = hal_lock(), i;
    for (i = 0; i < SYN_VOICES; i++)
        if (syn.v[i].n.live && syn.v[i].held && syn.v[i].note == from && !syn.v[i].drum_pitch) {
            syn.v[i].pitch += ((int32_t)to - (int32_t)from) * 16 * 256;
            syn.v[i].note = (uint8_t)to;
            syn.press[to & 127u] = syn.press[from & 127u];
            syn.press[from & 127u] = 0;
            hal_midi_out(0x80u, from & 127u, 0);   /* (outside, the old note ends and the new one starts) */
            hal_midi_out(0x90u, to & 127u, syn.v[i].vel);
        }
    for (i = 0; i < syn.mono_n; i++)
        if (syn.mono[i] == from)
            syn.mono[i] = (uint8_t)to;
    if (syn.last_pitch == (int32_t)from * 16 * 256)
        syn.last_pitch = (int32_t)to * 16 * 256;
    hal_unlock(s);
}

/* the main loop: a key down (vel 1..127) or up (vel 0) */
static void syn_note(uint32_t note, uint32_t vel)
{
    uint8_t w = syn.q_w;
    if ((uint8_t)(w + 1u) % 32u == syn.q_r)
        return;                           /* full: dropped */
    syn.q[w].note = (uint8_t)note;
    syn.q[w].vel = (uint8_t)vel;
    syn.q_w = (uint8_t)((w + 1u) % 32u);
}
/* the main loop: a note that came in over MIDI (it sounds, and is not sent out again) */
static void syn_note_in(uint32_t note, uint32_t vel) { syn_note(note, (vel & 127u) | 0x80u); }

static void syn_play(uint32_t note, uint32_t vel);
/* GLIDE on: the newest held key sounds; let go, the one held before it comes back */
static int syn_mono(uint32_t note, uint32_t vel)
{
    uint32_t i, k = 0, was = syn.mono_n ? syn.mono[syn.mono_n - 1u] : 255u;
    if (!syn.glide) {
        syn.mono_n = 0;
        return 0;
    }
    for (i = 0; i < syn.mono_n; i++)      /* out of the stack; a key down goes on its top */
        if (syn.mono[i] != note) {
            syn.mono_vel[k] = syn.mono_vel[i];
            syn.mono[k++] = syn.mono[i];
        }
    if (vel && k == 8u) {
        memmove(syn.mono, syn.mono + 1, 7);
        memmove(syn.mono_vel, syn.mono_vel + 1, 7);
        k = 7;
    }
    if (vel) {
        syn.mono_vel[k] = (uint8_t)vel;
        syn.mono[k++] = (uint8_t)note;
    }
    syn.mono_n = (uint8_t)k;
    if (vel) {
        return 0;                         /* (the caller starts it, in the voice that sounds) */
    }
    if (note != was)
        return 1;                         /* a key under the sounding one let go: nothing to hear */
    if (k) {                              /* back to the key still held */
        uint8_t back = syn.mono[k - 1u];
        syn.mono_n = (uint8_t)(k - 1u);
        syn_play(back, syn.mono_vel[k - 1u]);   /* (as hard as it was struck) */
        return 1;
    }
    return 0;                             /* the last key: an ordinary release */
}

/* How much a sound answers to how hard it is played: every operator listens SYN_TOUCH steps (of the DX7's 0..7) more
 * than its sound says. The sounds were made with 1 to 4, which is 2 to 5 dB between a light and a hard press on these
 * keys: hardly felt (issue 1). With 2 more it is about twice that, and the modulators open as much: harder is brighter.
 * An operator that does not listen at all stays so (an organ plays one loudness). A press of 100, what the keys were
 * before they felt anything, sounds as it did. Called right after fm6_note_init:
 * the envelope has not moved yet, so its first stage is set again from the new level. gap: what the press left out
 * (the most of any modulator, of any carrier): leaning on the key gives part of it back (syn_part) */
#define SYN_TOUCH 2
static void syn_touch(fm6_note_t *n, const uint8_t *p, int32_t vel, int16_t *gap)
{
    uint32_t k, car = fm6_carriers(p[FP_ALG] & 31u);
    gap[0] = gap[1] = 0;
    for (k = 0; k < 6u; k++) {
        const uint8_t *op = p + k * FP_OP;
        int32_t more = !op[FP_KVS] ? 0 : op[FP_KVS] + SYN_TOUCH > 7 ? 7 : op[FP_KVS] + SYN_TOUCH;
        int32_t ol = n->env[k].outlevel + fm6_scale_vel(vel, more) - fm6_scale_vel(vel, op[FP_KVS]);
        int32_t under = fm6_scale_vel(127, more) - fm6_scale_vel(vel, more);
        if (under > gap[(car >> k) & 1u])
            gap[(car >> k) & 1u] = (int16_t)under;
        if (ol == n->env[k].outlevel)
            continue;
        n->env[k].outlevel = (int16_t)(ol < 0 ? 0 : ol);
        fm6_env_advance(&n->env[k], op, 0);
    }
}

/* a note of a part starts (vel 1..127) or is let go (vel 0), in the sound only. GLIDE and its one note at a
 * time are the keys' (part 0) */
static void syn_play_part(uint32_t part, uint32_t note, uint32_t vel)
{
    const uint8_t *p = part_patch(part);
    uint32_t kit = p[FP_ALG] & KIT_FLAG, pad = note % 12u;
    uint32_t id = kit ? pads[pad].sound : 0, pitch = kit ? pads[pad].pitch : note;
    syn_voice_t *v = 0;
    uint32_t i, was_live;
    if (!kit && !part && syn_mono(note, vel))
        return;
    if (!vel) {
        for (i = 0; i < SYN_VOICES; i++)
            if (syn.v[i].held && syn.v[i].note == note && syn.v[i].part == part) {
                uint32_t k;
                syn.v[i].held = 0;
                for (k = 0; k < 6u; k++)
                    syn.v[i].rel_from[k] = syn.v[i].n.env[k].level;
                fm6_note_key(&syn.v[i].n, syn.v[i].drum_id ? drum[syn.v[i].drum_id] : p, 0);
            }
        return;
    }
    if (kit && !id)
        fx_kick();                        /* (PUMP) */
    if (id) {
        id = kit_drum(p, id);
        p = drum[id];
    }
    if (!part)
        syn.last_drum = (uint8_t)id;
    if (kit && pads[pad].sound == HAT) {                     /* closing the pedal stops open hats on this track */
        for (i = 0; i < SYN_VOICES; i++) {
            syn_voice_t *h = &syn.v[i];
            if (h->n.live && h->part == part && h->drum_id % KIT_N == OPEN_HAT) {
                h->held = 0;
                h->drum_id = (uint8_t)id;
                fm6_note_key(&h->n, p, 0);
                /* A tapped hat may already be in its long release. */
                for (uint32_t k = 0; k < 6u; k++)
                    fm6_env_advance(&h->n.env[k], p + k * FP_OP, 3u);
            }
        }
    }
    for (i = 0; i < SYN_VOICES && !v; i++)   /* GLIDE on: the keys' one voice, whatever it plays */
        if (!kit && !part && syn.glide && syn.v[i].n.live && !syn.v[i].part)
            v = &syn.v[i];
    for (i = 0; i < SYN_VOICES && !v; i++)   /* the same note of the same part again, else a free voice, else the oldest */
        if (syn.v[i].n.live && syn.v[i].note == note && syn.v[i].part == part)
            v = &syn.v[i];
    for (i = 0, was_live = 0; i < SYN_VOICES; i++)
        was_live += syn.v[i].n.live != 0;
    for (i = 0; i < SYN_VOICES && !v && was_live < (syn.limit ? syn.limit : SYN_VOICES); i++)
        if (!syn.v[i].n.live)
            v = &syn.v[i];
    if (!v) {
        v = &syn.v[0];
        for (i = 1; i < SYN_VOICES; i++)
            if (syn.v[i].born < v->born)
                v = &syn.v[i];
    }
    was_live = v->n.live && v->part == part;   /* (a voice taken from another part starts afresh) */
    v->drum_id = (uint8_t)id;
    v->drum_pitch = kit ? (uint8_t)pitch : 0;
    fm6_note_init(&v->n, p, (int32_t)pitch + p[FP_TRNSP] - 24, (int32_t)vel, !was_live);
    syn_touch(&v->n, p, (int32_t)vel, v->gap);
    fm6_lfo_key(part ? &syn.track[part - 1u].lfo : &syn.lfo);
    v->note = (uint8_t)note;
    v->part = (uint8_t)part;
    if (kit || part || !syn.glide)
        v->pitch = (int32_t)note * 16 * 256;
    else if (!was_live)                   /* GLIDE: from where the pitch is, or was last */
        v->pitch = syn.last_pitch ? syn.last_pitch : (int32_t)note * 16 * 256;
    if (!part)
        syn.last_pitch = (int32_t)note * 16 * 256;
    v->held = 1;
    v->born = ++syn.clock;
    v->vel = (uint8_t)vel;
    if (!was_live) {                      /* (a note that still sounds comes down from its pressure over some blocks: no step) */
        v->lean = 0;
        v->lean_g = 4096;
    }
}
static void syn_play(uint32_t note, uint32_t vel) { syn_play_part(0, note, vel); }

/* what envelope level (the core's units) the patch level lv (0..99) is for envelope e (fm6_env_advance) */
static int32_t syn_env_at(const fm6_env_t *e, int32_t lv)
{
    int32_t a = ((fm6_scaleout(lv) >> 1) << 6) + e->outlevel - 4256;
    return (a < 16 ? 16 : a) << 16;
}
/* for the screen: where the newest sounding note's envelopes are. A stage is one segment of the picture
 * (attack: up to level 1; decay: level 1 to level 3; released: from where it was let go to level 4) and the progress is the
 * envelope's level between that segment's two ends, so the dot always runs the whole segment */
static void syn_follow(void)
{
    const uint8_t *p = syn.patch;
    const syn_voice_t *v = 0;
    uint32_t i, k;
    uint8_t held = 0;
    for (i = 0; i < SYN_VOICES; i++) {    /* (the keys' notes: the screen shows their sound) */
        if (syn.v[i].part)
            continue;
        if (syn.v[i].n.live && (!v || syn.v[i].born > v->born))
            v = &syn.v[i];
        held |= syn.v[i].n.live && syn.v[i].held;
    }
    syn.any_held = held;
    syn.op_note = v ? v->born : 0u;
    if (v && v->drum_id)
        p = drum[v->drum_id];
    for (k = 0; k < 6u; k++) {
        const uint8_t *op = p + k * FP_OP;
        const fm6_env_t *e;
        int32_t from, to, at;
        uint32_t st;
        if (!v || v->n.env[k].ix >= 4u) {
            syn.op_stage[k] = 4;
            syn.op_prog[k] = 0;
            continue;
        }
        e = &v->n.env[k];
        st = e->ix == 0u ? 0u : e->ix < 3u ? 1u : e->down ? 2u : 3u;
        from = st == 3u ? v->rel_from[k] : syn_env_at(e, st == 0u ? 0 : op[FP_L1]);
        to = syn_env_at(e, st == 0u ? op[FP_L1] : st == 1u ? op[FP_L1 + 2] : op[FP_L1 + 3]);
        if (st == 0u && to > (1716 << 16))
            from = 1716 << 16;            /* (a rising envelope starts from here) */
        at = e->level;
        syn.op_stage[k] = (uint8_t)st;
        if (st == 3u && from == to) {
            syn.op_prog[k] = 255;         /* let go where the release ends */
        } else if (st == 2u || from == to) {
            syn.op_prog[k] = 128;         /* held, or a stage that only waits: the middle */
        } else {
            int32_t span = (to - from) / 4096, pr = span ? (at - from) / 4096 * 255 / span : 255;
            syn.op_prog[k] = (uint8_t)(pr < 0 ? 0 : pr > 255 ? 255 : pr);
        }
    }
}

/* the audio context: a note the instrument plays itself (a key, the arpeggiator, the sequencer): in the sound
 * and out over MIDI, channel 1 */
static void syn_event(uint32_t note, uint32_t vel)
{
    hal_midi_out(vel ? 0x90u : 0x80u, note & 127u, vel ? vel & 127u : 0u);
    syn_play(note, vel);
}
/* the audio context: a note a track plays (part 1..SYN_TRACKS): in its sound, and out over MIDI on the channel after
 * the keys' (track 1: channel 2) */
static void syn_event_part(uint32_t part, uint32_t note, uint32_t vel)
{
    if (part > SYN_TRACKS)
        return;
    hal_midi_out((vel ? 0x90u : 0x80u) | part, note & 127u, vel ? vel & 127u : 0u);
    syn_play_part(part, note, vel);
}

/* the last stage: up to 0.6 of full scale as it is; above that it bends over and never passes full scale, so
 * many loud notes press together instead of breaking up */
static int32_t syn_soft(int32_t x)
{
    int32_t a = x < 0 ? -x : x, d;
    if (a <= 5000000)
        return x;
    d = (a - 5000000) >> 8;
    d = d > 100000 ? 100000 : d;
    a = 5000000 + ((d * 13235 / (13235 + d)) << 8);   /* (13235: what is left to full scale, >> 8) */
    return x < 0 ? -a : a;
}

/* the audio context: AUDIO_BLOCK stereo frames, Q23 */
/* the audio context: a short quiet tick, higher on the bar's first beat (the sequencer, recording) */
#define CLICK_N 1024u
static void syn_click(uint32_t first)
{
    syn.click_left = CLICK_N;
    syn.click_ph = 0;
    syn.click_inc = (first ? 1760u : 880u) * (0xFFFFFFFFu / AUDIO_FS);
}

/* A block's work, shared out. The parts are independent on their way to the shared effects: a part's notes, its
 * LFO and its own effects touch only that part's state. So with a second core (hal_c1_*) some of the tracks are
 * rendered there while this core does the keys' part and the rest; each core adds into a sum of its own (blk.sum),
 * and the sums are added up after. They are integers: the result is the same to the bit as one core's, whichever
 * way the parts are shared out. What parts share is done before the split (the notes' events, voice stealing, the
 * LFOs' blocks) or after it (the shared effects, the master). The way Felucca, Jangada, X0X and SLOOP use the
 * FM-1's second core. */
static struct {
    int32_t lv[1 + SYN_TRACKS], ld[1 + SYN_TRACKS];   /* each part's LFO this block */
    int32_t peak[6];                                  /* the keys' operators' levels (for the screen): this core's */
    int32_t mix[(1 + SYN_TRACKS) * FM6_N];            /* each part's notes together, a part after the other */
    fx_sum_t sum[2];                                  /* what each core's parts come to */
    uint32_t shared;                                  /* parts the second core took last block (bits; for the tests) */
} blk;

/* how far (Q24 of an octave) a note leant on by lean (0 .. 127 << 8) is off its pitch when the LFO stands at lv
 * (0 .. 1, Q24), in a sound whose LFO moves the pitch by depth (0..99): with all of it 8 + depth / 4 cents each way
 * (it was 25 + depth / 2 when a firm lean was half of it, about 12 cents: a bit much, Mika on the FM-1, 2026-12-19) */
static int32_t syn_lean_pitch(int32_t lv, int32_t lean, uint32_t depth)
{
    return (((lv - (1 << 23)) >> 9) * ((lean * (int32_t)(8u + depth / 4u)) >> 8)) / 149;
}

/* part `part`: its notes into its stretch of blk.mix, then through its own effects into sum */
static void syn_part(uint32_t part, fx_sum_t *sum)
{
    static const int32_t DT[6] = {0, 0, 0, 0, 0, 0};
    const uint8_t *base = part_patch(part);
    int32_t tone = part ? syn.track[part - 1u].tone : syn.tone;
    int32_t bus[FM6_N], *mx = blk.mix + part * FM6_N;
    uint32_t i, k;
    memset(mx, 0, FM6_N * sizeof *mx);
    for (i = 0; i < SYN_VOICES; i++) {
        syn_voice_t *v = &syn.v[i];
        int32_t lf;
        if (!v->n.live || v->part != part)
            continue;
        const uint8_t *p = v->drum_id ? drum[v->drum_id] : base;
        uint32_t alg = p[FP_ALG] & 31u;
        if (v->pitch != (int32_t)v->note * 16 * 256) {   /* GLIDE: an octave in 5 ms .. 2 s */
            int32_t want = (int32_t)v->note * 16 * 256, ms = 5 + syn.glide * syn.glide / 5;
            int32_t step = 192 * 256 * 1000 / (ms * (AUDIO_FS / AUDIO_BLOCK));
            step = step < 1 ? 1 : step;
            v->pitch = !syn.glide || v->part ? want : v->pitch < want ? (v->pitch + step > want ? want : v->pitch + step)
                                                           : (v->pitch - step < want ? want : v->pitch - step);
        }
        lf = fm6_note_logfreq((v->drum_pitch ? v->drum_pitch * 16 : v->pitch >> 8) + (p[FP_TRNSP] - 24) * 16,
                              ((v->pitch & 255) >> 4) + syn.tune * 2366 / 1000);   /* (a cent: 2.366 / 4096) */
        /* PRESSURE: a key leant on while it sounds (the keys' part, not a drum). The note wavers at the sound's own
         * LFO, 8 cents each way with all of it and more the more the sound's LFO already moves the pitch (to 32),
         * whatever the LFO's delay; and its modulators open by up to 6 dB (brighter) and it gets up to 2 dB
         * louder. A soft note gets more: three quarters of what its soft press took from the modulators, half of what
         * it took from the carriers (6 dB more on a dull note was not to be heard: issue 1). No knob: it does this on
         * every sound. ~12 ms to follow (a block is 1.45 ms) */
        int32_t open, g0 = v->lean_g, g1 = 4096;
        {
            int32_t want = part || v->drum_id ? 0 : !v->held ? v->lean :   /* (let go: it rings out as it was) */
                           (syn.press[v->note & 127u] > syn.press_all ? syn.press[v->note & 127u] : syn.press_all) << 8;
            v->lean += (want - v->lean) / 8;
            if (v->lean < 8 && !want)
                v->lean = 0;
        }
        open = v->lean * (516 + (v->gap[0] > 600 ? 600 : v->gap[0]) * 3 / 2);      /* Q24 of an octave */
        if (v->lean) {
            lf += syn_lean_pitch(blk.lv[part], v->lean, p[FP_LPMD] % 100u);
            g1 = fm6_exp2(v->lean * (172 + (v->gap[1] > 512 ? 512 : v->gap[1]))) >> 12;
        }
        v->lean_g = g1;
        if (fm6_note_compute(&v->n, p, bus, blk.lv[part], blk.ld[part], lf, alg, p[FP_FB] & 7, DT, (tone << 16) + open)) {
            /* another sound for the keys (syn_cut): their notes out over this block; 256 at the start, down by one a sample */
            int32_t g = (int32_t)syn.cut * 32, fade = syn.cut && !part;
            for (k = 0; k < FM6_N; k++) {
                int32_t x = bus[k] - v->n.dc;
                v->n.dc += x >> 10;       /* ~7 Hz high-pass: FM leaves sidebands at 0 Hz */
                x >>= 6;                  /* room for twelve notes on the way through the effects; made up at the end */
                if ((g0 | g1) != 4096) {  /* leant on: louder, from the last block's gain to this one's */
                    int32_t lg = g0 + (g1 - g0) * (int32_t)(k + 1u) / FM6_N;
                    x = ((x >> 8) * lg + (((x & 255) * lg) >> 8)) >> 4;
                }
                mx[k] += fade ? (x >> 8) * (g - (int32_t)(k * 32u / FM6_N)) : x;
            }
        }
        if (!part && v->drum_id == syn.last_drum)   /* only light operators of the displayed drum */
            for (k = 0; k < 6u; k++)
                if (v->n.op[k].level_in > blk.peak[k])
                    blk.peak[k] = v->n.op[k].level_in;
        if (fm6_note_done(&v->n, p, alg))
            v->n.live = 0;
    }
    fx_own(part, mx, FM6_N, sum);
}

/* the second core's share of a block: the tracks in `parts` (bit t: part t), into its own sum */
static void syn_c1_job(uint32_t parts)
{
    uint32_t t;
    memset(&blk.sum[1], 0, sizeof blk.sum[1]);
    for (t = 1; t <= SYN_TRACKS; t++)
        if ((parts >> t) & 1u)
            syn_part(t, &blk.sum[1]);
}

/* which of the sounding tracks go to the second core: the share that leaves the busier core the least to do, by
 * what a note, an effect and the shared effects cost (tenths of a microsecond a block, measured in the browser
 * build; the keys' part and the shared effects are always this core's). None when that saves less than the
 * handing over costs */
#define SYN_C1_HAND 6u
static uint32_t syn_split(uint32_t sounding)
{
    uint32_t cost[1 + SYN_TRACKS], own = 20, all = 0, best = 0, lo, m, t, i;
    for (t = 0; t <= SYN_TRACKS; t++) {
        const uint8_t *on = t ? fx.ton[t - 1u] : fx.lon;
        cost[t] = 0;
        if (!((sounding >> t) & 1u) && t)
            continue;
        for (i = 0; i < SYN_VOICES; i++)
            cost[t] += syn.v[i].n.live && syn.v[i].part == t ? 10u : 0u;
        cost[t] += (on[FX_DIST] ? 7u : 0u) + (on[FX_FILTER] ? 13u : 0u) + (on[FX_PHASER] ? 10u : 0u);
    }
    /* (a shared effect runs once, whoever has it on, and until it has rung out; ALL's own three run left and right) */
    own += (fx.run[0] ? 13u : 0u) + (fx.run[1] ? 16u : 0u) + (fx.run[2] ? 30u : 0u);
    own += (fx.all_lon[FX_DIST] ? 14u : 0u) + (fx.all_lon[FX_FILTER] ? 26u : 0u) + (fx.all_lon[FX_PHASER] ? 20u : 0u);
    own += cost[0];
    for (t = 1; t <= SYN_TRACKS; t++)
        all += cost[t];
    lo = own + all;
    for (m = 2; m < (2u << SYN_TRACKS); m += 2u) {    /* every set of tracks (bit 0, the keys' part: never) */
        uint32_t there = 0, here, w;
        if (m & ~sounding)
            continue;
        for (t = 1; t <= SYN_TRACKS; t++)
            if ((m >> t) & 1u)
                there += cost[t];
        here = own + all - there;
        w = (here > there ? here : there) + SYN_C1_HAND;
        if (w < lo) {
            lo = w;
            best = m;
        }
    }
    return best;
}

static void syn_render(int32_t *out)
{
    int32_t fl[FM6_N], fr[FM6_N];
    uint32_t i, k, sounding = 0, there;
    while (syn.q_r != syn.q_w) {
        if (syn.q[syn.q_r].vel & 0x80u)   /* from MIDI in: not sent out again */
            syn_play(syn.q[syn.q_r].note, syn.q[syn.q_r].vel & 127u);
        else
            syn_event(syn.q[syn.q_r].note, syn.q[syn.q_r].vel);
        syn.q_r = (uint8_t)((syn.q_r + 1u) % 32u);
    }
    fx.pump.kit = 0;
    for (i = 0; i <= SYN_TRACKS; i++)
        fx.pump.kit |= (uint8_t)((part_patch(i)[FP_ALG] & KIT_FLAG) != 0u) << i;
    fx_begin();
    for (i = 0; i < SYN_VOICES; i++)      /* each part's LFO, once a block: the keys' always, a track's while it sounds */
        if (syn.v[i].n.live)
            sounding |= 1u << syn.v[i].part;
    blk.lv[0] = fm6_lfo_sample(&syn.lfo);
    blk.ld[0] = fm6_lfo_delay(&syn.lfo);
    for (i = 1; i <= SYN_TRACKS; i++) {
        blk.lv[i] = blk.ld[i] = 0;
        if (sounding & (1u << i)) {
            blk.lv[i] = fm6_lfo_sample(&syn.track[i - 1u].lfo);
            blk.ld[i] = fm6_lfo_delay(&syn.track[i - 1u].lfo);
        }
    }
    for (k = 0; k < 6u; k++)
        blk.peak[k] = 0;
    memset(&blk.sum[0], 0, sizeof blk.sum[0]);
    there = hal_c1_on() ? syn_split(sounding) : 0u;   /* the second core's tracks, if it is there and it pays */
    if (there && !hal_c1_run(syn_c1_job, there))
        there = 0;
    blk.shared = there;
    for (i = 0; i <= SYN_TRACKS; i++)     /* this core's: the keys' part always (its effects ring on), the tracks sounding */
        if ((!i || ((sounding >> i) & 1u)) && !((there >> i) & 1u))
            syn_part(i, &blk.sum[0]);
    if (there) {
        if (hal_c1_wait())                /* it stopped answering (held from now on): its tracks here */
            syn_c1_job(there);
        for (k = 0; k < FM6_N; k++) {
            blk.sum[0].dry[k] += blk.sum[1].dry[k];
            blk.sum[0].ch[k] += blk.sum[1].ch[k];
            blk.sum[0].dl[k] += blk.sum[1].dl[k];
            blk.sum[0].rv[k] += blk.sum[1].rv[k];
        }
    }
    if (syn.cut) {                        /* ... then the next one is the keys' patch; the tracks' notes play on */
        if (!--syn.cut) {
            for (i = 0; i < SYN_VOICES; i++)
                if (!syn.v[i].part)
                    syn.v[i].n.live = 0;
            syn.mono_n = 0;
            memcpy(syn.patch, syn.next, FP_SIZE);
            syn.tone = syn.next_tone;
            fm6_lfo_reset(&syn.lfo, syn.patch);
            for (k = 0; k < 6u; k++)
                blk.peak[k] = 0;
        }
    }
    for (k = 0; k < 6u; k++)
        syn.op_level[k] = blk.peak[k];
    syn_follow();
    fx_shared(&blk.sum[0], fl, fr, FM6_N);
    for (k = 0; k < FM6_N; k++) {
        /* x master / 1024 in 32 bits (no 64-bit multiply in this loop: felucca-bsp docs/CPU.md) */
        int32_t m = (int32_t)syn.master;
        if (syn.click_left) {             /* a triangle, dying away; it is not sent through the effects */
            int32_t x = (int32_t)syn.click_ph >> 8, tri = (x < 0 ? -x : x) * 2 - 8388608;
            int32_t c = (tri >> 10) * (int32_t)(syn.click_left * 80u >> 10);
            fl[k] += c;
            fr[k] += c;
            syn.click_ph += syn.click_inc;
            syn.click_left--;
        }
        int32_t xl = syn_soft(2 * ((fl[k] >> 10) * m + (((fl[k] & 1023) * m) >> 10)));
        int32_t xr = syn_soft(2 * ((fr[k] >> 10) * m + (((fr[k] & 1023) * m) >> 10)));
        out[2u * k] = xl > 8388607 ? 8388607 : xl < -8388607 ? -8388607 : xl;
        out[2u * k + 1u] = xr > 8388607 ? 8388607 : xr < -8388607 ? -8388607 : xr;
        if (!(k & 1u))                    /* the screen's scope: every other sample of the left side, before MASTER */
            syn.scope[syn.scope_w++ & (SCOPE_N - 1u)] = (int16_t)(fl[k] > 8388607 ? 32767 : fl[k] < -8388607 ? -32767 : fl[k] >> 8);
    }
}
