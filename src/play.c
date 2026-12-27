/* SPDX-License-Identifier: GPL-3.0-only */
/* What plays the notes besides the keys: the clock, the arpeggiator and the sequencer. They run in the
 * audio context, a block at a time (play_block, before the synth renders), so their timing does not depend
 * on the main loop. The main loop sets the settings (single bytes) and, under hal_lock, the arpeggiator's
 * keys; it writes the pattern being recorded a byte at a time.
 *
 * The sequencer is one loop, one to four bars long (play.bars), and four tracks in it. A
 * track's rate is how finely it divides the loop: in a bar a sixteenth track has 16 steps, an eighth track 8, a
 * sixteenth-triplet track 24. So the tracks always come round together. A track's pattern keeps its length in
 * steps (pat.len): what the loop and its rate make it (seq_relen).
 *
 * The picked one (play.pattern) is the instrument in the
 * hands: its notes sound with the keys' sound (part 0), whatever that is turned to. A track that has been
 * left keeps the sound it had then (play.own, the synth's part 1 + track) and plays on with it.
 *
 * Both can run at once: the arpeggiator then takes its steps from the loop's clock, in the sound in the hands, and what
 * it plays can be recorded into the picked track (play.arec; app.c takes the notes from play.aev). */
#define ARP_KEYS 16
#define SEQ_PATTERNS 16                   /* (the room a store has for them: the first SEQ_TRACKS are the tracks, the rest
                                           * is left from when there were sixteen patterns to choose from, and kept empty) */
#define SEQ_TRACKS 4                      /* the sequencer's tracks: they play together, each its own pattern */
#define SEQ_STEPS 16                      /* a stored pattern's steps: a track's first sixteen */
#define SEQ_LONG 128                      /* how many steps a track can have: four bars of thirty-seconds */
#define SEQ_MORE 120                      /* its steps after the first sixteen: the room for them (five messages of 24) */
enum { PM_OFF, PM_ARP = 1, PM_SEQ = 2 };   /* bits: the arpeggiator can run over the loop, on its clock */
#define ARP_T SEQ_TRACKS                  /* the arpeggiator's place among the tracks' sounding notes */
enum { AM_ORDER, AM_UP, AM_DOWN, AM_INCL, AM_EXCL, AM_RANDOM, AM_REPEAT, AM_COUNT };   /* (ORDER first: as entered) */
/* a step: n notes. off: bit 0, the step is silenced; the bits above it, how many steps its notes last, less one
 * (0: one step, as every note was once; STEP_LONG at most, so the byte stays under 128 for the messages) */
typedef struct { uint8_t n, off, note[4]; } seq_step_t;
/* n: its lower three bits. Above them how hard the step was struck, in fifteenths (0: 100, as every note was once; at
 * most 15, so this byte stays under 128 too) */
#define STEP_LONG 64u
#define step_n(st) ((st)->n & 7u)
#define step_vel(st) ((st)->n >> 3 ? ((uint32_t)(st)->n >> 3) * 8u + 7u : 100u)
#define step_level(vel) ((vel) == 100u ? 0u : (vel) < 12u ? 1u : (vel) > 127u ? 15u : ((vel) - 3u) / 8u)
#define step_clean(n) ((uint8_t)(((n) & 7u) > 4u ? ((n) & 0x78u) | 4u : (n) & 127u))
#define step_off(st) ((st)->off & 1u)
#define step_len(st) (((uint32_t)(st)->off >> 1) + 1u)
typedef struct { seq_step_t step[SEQ_STEPS]; uint8_t len; } seq_pattern_t;

static struct {
    /* settings */
    uint8_t mode;                         /* PM_*: bits */
    uint16_t tempo;                       /* beats a minute */
    uint8_t swing;                        /* 50 (even) .. 75: the share of a pair of steps the first one takes */
    uint8_t arp_mode, arp_oct, arp_rate, arp_gate;
    uint8_t arp_stop;                     /* PLAY / STOP: the arpeggiator is stopped (its notes stay) */
    uint8_t hold;                         /* 1 HOLD: the keys collect notes (below); 2 LOOP: the notes stay, the keys play */
    uint8_t seq_gate, pattern, playing;   /* pattern: the track picked */
    uint8_t trate[SEQ_TRACKS];            /* each track's rate (RATE_*): they keep one beat, each its own share of it */
    uint8_t bars;                         /* the loop's length in bars: 1..4 */
    uint8_t free;                         /* the first recording into an empty loop is a free one: it makes the tempo and the bars (app.c) */
    uint8_t open;                         /* that recording runs: no loop yet, nothing plays but the keys, ... */
    uint32_t opos;                        /* ... and this many samples of it are gone */
    uint8_t own;                          /* bit t: track t has a sound of its own (it was left: app.c) */
    uint8_t mute;                         /* bit t: track t is silent */
    uint8_t flip;                         /* bit t: at the next bar track t falls silent, or comes back */
    uint8_t stop;                         /* the loop stops when the bar is over (PLAY): 1; 2: it is over */
    int8_t shift;                         /* semitones on every note played here: the octave and TRANSP now. The
                                           * arpeggiator's keys and the patterns hold notes without them, so
                                           * OCT- / OCT+ and TRANSP move what is already playing */
    /* the arpeggiator's notes, in the order pressed: the keys held down or, with HOLD, the notes collected */
    uint8_t key[ARP_KEYS], nkeys;
    uint8_t kvel[ARP_KEYS];               /* ... and how hard each was struck */
    /* running */
    uint32_t pos_q8, len_q8;              /* samples into the step, the step's length */
    uint32_t step;                        /* steps played since the start (the arpeggiator's) */
    uint8_t arp_odd;                      /* its step is the second of a pair (SWING) */
    uint8_t arp_now;                      /* for the screen: which of its notes */
    uint32_t arp_at;                      /* over the loop: the loop's step (at the arpeggiator's rate) it is in, + 1; 0: not there */
    uint8_t arec;                         /* what it plays goes into the picked track: ... */
    uint8_t arec_at;                      /* ... the track's step + 1 that got the last one (a step takes one) */
    uint8_t aw, ar;                       /* ... its notes on their way to the main loop: written, read */
    struct { uint8_t note, vel, step; } aev[16];
    /* the sequencer: where the loop is, in SEQ_BEAT to a beat. One clock for all the tracks: a track's step is
     * worked out from it, so whatever is changed while it plays (a rate, the tempo, the loop's length), they
     * stay together. tstep: the step a track is playing + 1 (0: none yet) */
    uint32_t lpos;
    uint32_t tstep[SEQ_TRACKS];
    uint8_t click;                        /* a tick on every beat while it plays (it is being recorded: app.c) */
    uint8_t tskip[SEQ_TRACKS];            /* a step + 1 that is not to sound when it starts, once: its notes were
                                           * just played into it by hand, a little early (0: none) */
    uint32_t tleft[SEQ_TRACKS];           /* how long its notes sounding still last, on the loop's clock (0: let go) */
    uint32_t rnd;
    /* the notes the step started, a track each (to let go at its gate), and the part they sound in; the last: the arpeggiator's */
    uint8_t sounding[SEQ_TRACKS + 1][4], nsound[SEQ_TRACKS + 1], spart[SEQ_TRACKS + 1];
    uint8_t gate_done;
    uint8_t now;                          /* for the screen: the sequencer's step playing */
    seq_pattern_t pat[SEQ_PATTERNS];      /* the tracks: their first sixteen steps and their lengths (1..SEQ_LONG) */
    seq_step_t more[SEQ_TRACKS][SEQ_MORE];   /* and their steps after those */
} play;

/* step i of track t */
static seq_step_t *seq_step(uint32_t t, uint32_t i)
{
    t %= SEQ_TRACKS;
    i %= SEQ_LONG;
    return i < SEQ_STEPS ? &play.pat[t].step[i] : &play.more[t][i - SEQ_STEPS];
}

/* a step as a fraction of a beat: 1/4 1/8 1/8T 1/16 1/16T 1/32 */
static const uint8_t RATE_NUM[6] = {1, 1, 1, 1, 1, 1}, RATE_DEN[6] = {1, 2, 3, 4, 6, 8};
static const char *const N_RATE[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const N_BARS[] = {"FREE", "1", "2", "3", "4"};   /* the loop's length in bars; FREE: what the first recording makes it */

/* the loop's clock counts SEQ_BEAT to a beat: AUDIO_BLOCK * tempo more every block, which is exact at every tempo;
 * and every rate's step is a whole number of them */
#define SEQ_BEAT (AUDIO_FS * 60u)

/* every track's length in steps: the loop's beats (a bar is four) times its rate's steps a beat */
static void seq_relen(void)
{
    uint32_t t, n;
    if (play.bars < 1u || play.bars > 4u)
        play.bars = 1;
    for (t = 0; t < SEQ_TRACKS; t++) {
        n = 4u * play.bars * RATE_DEN[play.trate[t] % 6u] / RATE_NUM[play.trate[t] % 6u];
        play.pat[t].len = (uint8_t)(n < 1u ? 1u : n > SEQ_LONG ? SEQ_LONG : n);
    }
}
static const char *const N_AMODE[] = {"ORDER", "UP", "DOWN", "INCL", "EXCL", "RAND", "RPT"};

static void play_init(void)
{
    uint32_t i;
    memset(&play, 0, sizeof play);
    play.tempo = 120;
    play.swing = 50;
    play.arp_oct = 1;
    play.arp_rate = 3;
    for (i = 0; i < SEQ_TRACKS; i++)
        play.trate[i] = 3;
    play.bars = 1;
    play.arp_gate = play.seq_gate = 50;
    play.rnd = 0x1234567u;
    for (i = 0; i < SEQ_PATTERNS; i++)
        play.pat[i].len = SEQ_STEPS;
    seq_relen();
}

static void play_release_track(uint32_t t)   /* a track's step's notes off (the arpeggiator: ARP_T) */
{
    uint32_t i;
    for (i = 0; i < play.nsound[t]; i++) {
        if (play.spart[t])
            syn_event_part(play.spart[t], play.sounding[t][i], 0);
        else
            syn_event(play.sounding[t][i], 0);
    }
    play.nsound[t] = 0;
    if (t < SEQ_TRACKS)
        play.tleft[t] = 0;
}
static void play_release(void)            /* all of them */
{
    uint32_t t;
    for (t = 0; t <= ARP_T; t++)
        play_release_track(t);
}

static uint8_t play_shifted(uint32_t note)
{
    int32_t n = (int32_t)note + play.shift;
    return (uint8_t)(n < 0 ? 0 : n > 127 ? 127 : n);
}

/* the arpeggiator from its first note, the one sounding let go. The audio context, or locked */
static void play_arp_top(void)
{
    play_release_track(ARP_T);
    play.pos_q8 = play.len_q8 = 0;
    play.step = 0;
    play.arp_at = 0;
    play.arp_odd = play.arp_now = 0;
}
static void play_arp_restart(void)        /* the main loop: only it; the loop plays on */
{
    uint32_t s = hal_lock();
    play_arp_top();
    hal_unlock(s);
}

/* the main loop: another mode, or the transport: from the top, nothing left sounding */
static void play_restart(void)
{
    uint32_t s = hal_lock();
    play_release();
    play_arp_top();
    play.lpos = 0;
    play.open = 0;
    play.stop = 0;
    memset(play.tskip, 0, sizeof play.tskip);
    memset(play.tstep, 0, sizeof play.tstep);
    play.now = 0;
    hal_unlock(s);
}

/* the arpeggiator's note for its n-th step: the keys in the mode's order, over the octaves */
static uint32_t arp_note(uint32_t n, uint32_t *place, uint32_t *vel)
{
    uint8_t k[ARP_KEYS];
    uint32_t nk = play.nkeys, i, j, total, at, cyc;
    memcpy(k, play.key, nk);
    if (play.arp_mode != AM_ORDER)
        for (i = 1; i < nk; i++)          /* by pitch */
            for (j = i; j && k[j - 1] > k[j]; j--) {
                uint8_t t = k[j];
                k[j] = k[j - 1];
                k[j - 1] = t;
            }
    total = nk * (play.arp_oct ? play.arp_oct : 1u);
    switch (play.arp_mode) {
    case AM_DOWN: at = total - 1u - n % total; break;
    case AM_INCL: cyc = 2u * total; at = n % cyc; at = at < total ? at : cyc - 1u - at; break;
    case AM_EXCL: cyc = total > 1u ? 2u * total - 2u : 1u; at = n % cyc; at = at < total ? at : cyc - at; break;
    case AM_RANDOM: play.rnd = play.rnd * 1664525u + 1013904223u; at = (play.rnd >> 16) % total; break;
    case AM_REPEAT: at = (n / 2u) % total; break;
    default: at = n % total; break;
    }
    *place = at;
    i = (uint32_t)k[at % nk] + 12u * (at / nk);
    *vel = 100;                           /* as hard as its key was struck */
    for (j = 0; j < nk; j++)
        if (play.key[j] == k[at % nk] && play.kvel[j])
            *vel = play.kvel[j];
    return i > 127u ? 127u : i;
}

/* the audio context, or locked: the tracks waiting for it fall silent (what they were sounding ends here) or come back */
static void play_flip(void)
{
    uint32_t t;
    for (t = 0; t < SEQ_TRACKS; t++)
        if ((play.flip >> t) & 1u) {
            play.mute ^= (uint8_t)(1u << t);
            if ((play.mute >> t) & 1u) {
                play.tleft[t] = 0;
                play_release_track(t);
            }
        }
    play.flip = 0;
}

/* the main loop, PLAY: does the loop stop with the bar? Then it is 1. Not when it was to already (pressed again: now), nor
 * in the first half beat of a bar: that was meant for the bar line and came a little late, so it stops at once */
static uint32_t play_stop(void)
{
    uint32_t s = hal_lock(), wait = play.playing && !play.stop && play.lpos % (4u * SEQ_BEAT) >= SEQ_BEAT / 2u;
    play.stop = (uint8_t)wait;
    hal_unlock(s);
    return wait;
}

/* the step of track t nearest to a place on the loop's clock (its length: past the last one, the loop's start again);
 * late: it is not the step that place is in, but the next */
static uint32_t seq_near(uint32_t t, uint32_t pos, uint32_t *late)
{
    uint32_t pair = 2u * SEQ_BEAT * RATE_NUM[play.trate[t] % 6u] / RATE_DEN[play.trate[t] % 6u];
    uint32_t on = pair / 100u * play.swing, k = pos / pair, w = pos - k * pair;
    *late = w >= on ? 2u * (w - on) >= pair - on : 2u * w >= on;
    return 2u * k + (w >= on) + *late;
}

/* the audio context: the arpeggiator, AUDIO_BLOCK samples on. Alone it counts its own steps. Over the loop (locked) a
 * step starts where the loop's clock has one at its rate, so the two stay together whatever is turned; notes that come
 * in a step's first half start at once (a finger a little late), later ones with the next */
static void play_arp_block(uint32_t locked)
{
    uint32_t pair, on, start = 0, len = 0, place, vel, note;
    if (!(play.mode & PM_ARP) || !play.nkeys || play.arp_stop) {
        if (play.nsound[ARP_T] || play.pos_q8 || play.step || play.arp_at)
            play_arp_top();
        return;
    }
    if (locked) {
        uint32_t k, w, second, at;
        pair = 2u * SEQ_BEAT * RATE_NUM[play.arp_rate % 6u] / RATE_DEN[play.arp_rate % 6u];
        on = pair / 100u * play.swing;
        k = play.lpos / pair;
        w = play.lpos - k * pair;
        second = w >= on;
        at = 2u * k + second + 1u;
        if (play.arp_at != at) {
            play.arp_at = at;
            len = second ? pair - on : on;
            start = 2u * (second ? w - on : w) < len;
            play.arp_odd = (uint8_t)second;
            if (start) {
                play.len_q8 = len / play.tempo * 256u;
                play.pos_q8 = 0;
            }
        }
    } else if (play.pos_q8 >= play.len_q8) {
        play.pos_q8 -= play.len_q8;
        pair = 2u * (AUDIO_FS * 60u * 256u / play.tempo) * RATE_NUM[play.arp_rate % 6u] / RATE_DEN[play.arp_rate % 6u];
        on = pair * play.swing / 100u;    /* SWING: the first of two steps the longer */
        play.arp_odd = play.step ? !play.arp_odd : 0u;
        play.len_q8 = play.arp_odd ? pair - on : on;
        play.arp_at = 0;
        start = 1;
    }
    if (start) {
        play_release_track(ARP_T);
        note = arp_note(play.step, &place, &vel);
        play.sounding[ARP_T][0] = part_kit(0) ? (uint8_t)note : play_shifted(note);
        play.nsound[ARP_T] = 1;
        play.spart[ARP_T] = 0;
        play.arp_now = (uint8_t)place;
        syn_event(play.sounding[ARP_T][0], vel);
        play.step++;
        play.gate_done = 0;
        if (locked && play.arec) {        /* recorded: into the step the picked track is in, one note a step */
            uint32_t t = play.pattern % SEQ_TRACKS, late, s = seq_near(t, play.lpos, &late) - late;
            s %= play.pat[t].len ? play.pat[t].len : 1u;
            if (play.arec_at != s + 1u) {
                play.arec_at = (uint8_t)(s + 1u);
                if (play.tstep[t] != s + 1u)   /* (it starts in this block: what it held is not heard with the new note) */
                    play.tskip[t] = (uint8_t)(s + 1u);
                if ((uint8_t)(play.aw - play.ar) < 16u) {
                    play.aev[play.aw % 16u].note = (uint8_t)note;
                    play.aev[play.aw % 16u].vel = (uint8_t)vel;
                    play.aev[play.aw % 16u].step = (uint8_t)s;
                    play.aw++;
                }
            }
        }
    }
    play.pos_q8 += AUDIO_BLOCK * 256u;
    if (!play.gate_done && play.pos_q8 >= play.len_q8 / 100u * play.arp_gate && play.arp_gate < 100u) {
        play_release_track(ARP_T);
        play.gate_done = 1;
    }
}

/* the audio context: AUDIO_BLOCK samples on */
static void play_block(void)
{
    uint32_t pair, on, t, i, runs = (play.mode & PM_SEQ) && play.playing;
    play_arp_block(runs && !play.open);
    if (!runs) {
        if (play.flip)                    /* (stopped: no bar to wait for) */
            play_flip();
        if (play.nsound[0] || play.nsound[1] || play.nsound[2] || play.nsound[3] ||
            play.lpos || play.tstep[0] || play.tstep[1] || play.tstep[2] || play.tstep[3]) {
            for (t = 0; t < SEQ_TRACKS; t++)
                play_release_track(t);
            play.lpos = 0;
            memset(play.tstep, 0, sizeof play.tstep);
        }
        return;
    }
    if (play.open) {
        play.opos += AUDIO_BLOCK;
        return;
    }
    /* the sequencer: one clock, the loop's; every track's step read off it by the track's rate (three steps of
     * one in the time of four of another), so they start together every time round */
    {
        uint32_t loop = 4u * (play.bars >= 1u && play.bars <= 4u ? play.bars : 1u) * SEQ_BEAT;
        if (play.lpos >= loop)            /* (the loop made shorter while it played) */
            play.lpos %= loop;
        if (play.stop == 2u) {            /* the bar is over: it stands still */
            play.stop = play.playing = 0;
            memset(play.tskip, 0, sizeof play.tskip);
            for (t = 0; t < SEQ_TRACKS; t++)   /* (the arpeggiator goes on alone) */
                play_release_track(t);
            play.lpos = 0;
            memset(play.tstep, 0, sizeof play.tstep);
            return;
        }
        if (play.flip && play.lpos % (4u * SEQ_BEAT) < AUDIO_BLOCK * play.tempo)   /* a bar starts in this block */
            play_flip();
        if (play.click && play.lpos % SEQ_BEAT < AUDIO_BLOCK * play.tempo)   /* a beat starts in this block */
            syn_click(play.lpos / SEQ_BEAT % 4u == 0u);
        for (t = 0; t < SEQ_TRACKS; t++) {
            const seq_pattern_t *pt = &play.pat[t];
            uint32_t len = pt->len ? pt->len : 1u, k, w, s;
            pair = 2u * SEQ_BEAT * RATE_NUM[play.trate[t] % 6u] / RATE_DEN[play.trate[t] % 6u];
            on = pair / 100u * play.swing;    /* SWING: the first of two steps the longer */
            k = play.lpos / pair;
            w = play.lpos - k * pair;
            s = (2u * k + (w >= on)) % len;
            if (play.tstep[t] != s + 1u) {    /* its step starts */
                const seq_step_t *st = seq_step(t, s);
                /* the picked track, and one never left, sound as the keys do; the others in the sound they kept */
                uint32_t part = t != play.pattern && ((play.own >> t) & 1u) ? 1u + t : 0u;
                if (play.tskip[t] == s + 1u) {
                    play.tskip[t] = 0;    /* (played by hand a moment ago: it is sounding under the keys) */
                    play_release_track(t);
                } else if (step_n(st) && !step_off(st) && !((play.mute >> t) & 1u)) {
                    /* its notes: what the track was sounding ends here. They last their steps' time (two steps:
                     * a pair, whatever SWING makes of each), of that GATE's share */
                    uint32_t l = step_len(st), time = l / 2u * pair + (l & 1u ? (s & 1u ? pair - on : on) : 0u);
                    play.tskip[t] = 0;
                    play_release_track(t);
                    play.spart[t] = (uint8_t)part;
                    play.tleft[t] = time / 100u * play.seq_gate;
                    if (!play.tleft[t])
                        play.tleft[t] = 1;
                    for (i = 0; i < step_n(st) && i < 4u; i++) {
                        play.sounding[t][i] = part_kit(part) ? st->note[i] : play_shifted(st->note[i]);
                        if (part)
                            syn_event_part(part, play.sounding[t][i], step_vel(st));
                        else
                            syn_event(play.sounding[t][i], step_vel(st));
                    }
                    play.nsound[t] = (uint8_t)(step_n(st) > 4u ? 4u : step_n(st));
                }
                play.tstep[t] = s + 1u;
            }
            if (t == play.pattern)
                play.now = (uint8_t)s;
            if (play.tleft[t]) {              /* (an empty step leaves a long note sounding) */
                if (play.tleft[t] > AUDIO_BLOCK * play.tempo) {
                    play.tleft[t] -= AUDIO_BLOCK * play.tempo;
                } else {
                    play.tleft[t] = 0;
                    play_release_track(t);
                }
            }
        }
        if (play.stop && play.lpos % (4u * SEQ_BEAT) + AUDIO_BLOCK * play.tempo >= 4u * SEQ_BEAT)
            play.stop = 2;
        play.lpos += AUDIO_BLOCK * play.tempo;
        if (play.lpos >= loop)
            play.lpos -= loop;
    }
}

/* the main loop, recording while the loop plays: the step of track t a note played now belongs in: the one
 * playing or, from its half on, the next one. That one is then not sounded when it starts: the key is */
static uint32_t seq_live_step(uint32_t t)
{
    uint32_t lock = hal_lock(), late, s;
    t %= SEQ_TRACKS;
    s = seq_near(t, play.lpos, &late) % (play.pat[t].len ? play.pat[t].len : 1u);
    if (late)
        play.tskip[t] = (uint8_t)(s + 1u);
    hal_unlock(lock);
    return s;
}

/* how many steps of track t a note lasts that was held for so much of the loop's clock, so that with GATE as it is
 * it sounds as long as it was held */
static uint32_t seq_steps_of(uint32_t t, uint32_t held)
{
    uint32_t sounds, l;
    t %= SEQ_TRACKS;
    sounds = SEQ_BEAT * RATE_NUM[play.trate[t] % 6u] / RATE_DEN[play.trate[t] % 6u] / 100u * (play.seq_gate ? play.seq_gate : 1u);   /* of one step */
    l = (held + sounds / 2u) / sounds;
    if (l > play.pat[t].len)
        l = play.pat[t].len;
    return l < 1u ? 1u : l > STEP_LONG ? STEP_LONG : l;
}
/* the main loop: ... that was held from `from` to now */
static uint32_t seq_held_steps(uint32_t t, uint32_t from)
{
    uint32_t loop = 4u * (play.bars >= 1u && play.bars <= 4u ? play.bars : 1u) * SEQ_BEAT, now = play.lpos;
    return seq_steps_of(t, now >= from ? now - from : now + loop - from);
}

/* no track has a note */
static uint32_t seq_empty(void)
{
    uint32_t t, i;
    for (t = 0; t < SEQ_TRACKS; t++)
        for (i = 0; i < SEQ_LONG; i++)
            if (step_n(seq_step(t, i)))
                return 0;
    return 1;
}

/* the main loop: a key (note) down or up while the arpeggiator is on. Without HOLD the notes are the keys
 * held. With HOLD the keys collect: a key pressed adds its note at the end, pressed again takes it out, and
 * letting go does nothing */
static void play_arp_key(uint32_t note, uint32_t vel, int down)
{
    uint32_t s = hal_lock(), i, k = 0;
    int in = 0;
    for (i = 0; i < play.nkeys; i++)
        in |= play.key[i] == note;
    if (down && !in) {                    /* a new note: at the end */
        if (play.nkeys < ARP_KEYS) {
            play.kvel[play.nkeys] = (uint8_t)vel;
            play.key[play.nkeys++] = (uint8_t)note;
        }
    } else if (play.hold ? down : !down) {   /* HOLD: a key pressed again takes its note out; else: the key let go */
        /* (LOOP never comes here: its keys play, app.c) */
        for (i = 0; i < play.nkeys; i++)
            if (play.key[i] != note) {
                play.kvel[k] = play.kvel[i];
                play.key[k++] = play.key[i];
            }
        play.nkeys = (uint8_t)k;
    }
    hal_unlock(s);
}
