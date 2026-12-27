/* SPDX-License-Identifier: GPL-3.0-only */
/* The firmware in the browser: src/ compiled to WebAssembly against a simulated FM-1, for the page and audio
 * worklet in web/emu (the export names are those of Felucca's emulator, which that page comes from): the clock
 * advances with the audio the worklet asks for, a block of audio is rendered whenever one is due, and the main
 * loop runs every 15 ms. */
#include <stdint.h>
#include <string.h>
#include "../src/hal.h"

static uint32_t web_now;                  /* ms */
static hal_input_t web_in = {0, 0, {0, 0, 0, 0, 0, 0, 0}, 700, 3, 0};
static uint16_t web_fb[SCR_W * SCR_H];    /* as the panel takes it: high byte first */
static uint32_t web_draws;

static void hal_input(hal_input_t *in)
{
    uint32_t k;
    *in = web_in;
    for (k = 0; k < NKEYS; k++)
        if (!in->vel[k])
            in->vel[k] = 100;             /* (the page's keys have no strength of their own; MIDI's have) */
    memset(web_in.enc, 0, sizeof web_in.enc);
}
static uint32_t hal_ms(void) { return web_now; }
static uint32_t hal_lock(void) { return 0; }
static void hal_unlock(uint32_t s) { (void)s; }
static uint8_t nor[0x100000];            /* the flash as the page keeps it between visits (Felucca's worklet: */
#define STORE_AT 0x97000u                 /* the sectors of its storage areas that hold something) */
static uint32_t web_writes;
static int hal_store_read(void *dst, uint32_t from, uint32_t n)
{
    if (from > 0x40000u || n > 0x40000u - from)
        return -1;
    memcpy(dst, nor + STORE_AT + from, n);
    return 0;
}
static uint32_t web_cut = ~0u;            /* (tests: the power goes after so many more sectors of the store) */
static int hal_store_write(const void *base, uint32_t total, uint32_t from, uint32_t n)
{
    uint32_t s;
    if (total > 0x40000u || from > total || n > total - from)
        return -1;
    for (s = from / 4096u; s * 4096u < from + n; s++) {   /* the pieces the change touches, each as a whole */
        uint32_t k = total - s * 4096u < 4096u ? total - s * 4096u : 4096u;
        if (!web_cut)
            break;
        web_cut -= web_cut != ~0u;
        memset(nor + STORE_AT + s * 4096u, 0xFF, 4096);
        memcpy(nor + STORE_AT + s * 4096u, (const uint8_t *)base + s * 4096u, k);
    }
    web_writes++;
    return 0;
}
#define KEEP_AT 0xC8000u                  /* (as on the FM-1) */
static uint32_t web_keeps, web_keep_fail, web_erases, web_erase_loud;
static int hal_keep_read(void *dst, uint32_t off, uint32_t n)
{
    if (off > KEEP_SIZE || n > KEEP_SIZE - off)
        return -1;
    memcpy(dst, nor + KEEP_AT + off, n);
    return 0;
}
static int hal_keep_prog(uint32_t off, const uint8_t *src)
{
    uint32_t i;
    if (off % 256u || off > KEEP_SIZE - 256u || web_keep_fail)   /* (web_keep_fail: the power is gone, for the tests) */
        return -1;
    for (i = 0; i < 256u; i++)
        nor[KEEP_AT + off + i] &= src[i];   /* (flash: a page clears bits, only an erase sets them) */
    web_keeps++;
    return 0;
}
static int web_loud(void);
static int hal_keep_erase(uint32_t off)
{
    if (off % 4096u || off > KEEP_SIZE - 4096u)
        return -1;
    memset(nor + KEEP_AT + off, 0xFF, 4096);
    web_erases++;
    web_erase_loud += (uint32_t)web_loud();
    return 0;
}
#define KEYS_AT 0xC7000u                  /* (as on the FM-1) */
static uint32_t web_keys_fail;
static int hal_keys_read(void *dst, uint32_t off, uint32_t n)
{
    if (off > KEYS_SIZE || n > KEYS_SIZE - off)
        return -1;
    memcpy(dst, nor + KEYS_AT + off, n);
    return 0;
}
static int hal_keys_prog(uint32_t off, const uint8_t *src)
{
    uint32_t i;
    if (off % 256u || off > KEYS_SIZE - 256u)
        return -1;
    if (web_keys_fail)                    /* (the power goes in the middle of a page, for the tests: half of it is there) */
        for (i = 0; i < 16u; i++)
            nor[KEYS_AT + off + i] &= src[i];
    else
        for (i = 0; i < 256u; i++)
            nor[KEYS_AT + off + i] &= src[i];
    return 0;
}
static int hal_keys_erase(void)
{
    memset(nor + KEYS_AT, 0xFF, KEYS_SIZE);
    web_erase_loud += (uint32_t)web_loud();
    return 0;
}
/* a second core for the tests: it takes the job and has it done at once (the split's sums and bookkeeping are
 * checked that way; that two cores do not get in each other's way is the device's to show) */
static int web_c1;
static int hal_c1_on(void) { return web_c1; }
static int hal_c1_run(void (*fn)(uint32_t), uint32_t arg) { if (!web_c1) return 0; fn(arg); return 1; }
static int hal_c1_wait(void) { return 0; }
static uint32_t web_led_btn, web_led_key;
static void hal_leds(uint32_t buttons, uint32_t keys) { web_led_btn = buttons; web_led_key = keys; }
static uint32_t web_mid_btn, web_mid_key, web_glow_btn, web_glow_key, web_breath_btn;
static void hal_leds_more(uint32_t mid_buttons, uint32_t mid_keys, uint32_t glow_buttons, uint32_t glow_keys, uint32_t breath_buttons)
{
    web_mid_btn = mid_buttons; web_mid_key = mid_keys; web_glow_btn = glow_buttons; web_glow_key = glow_keys; web_breath_btn = breath_buttons;
}
static uint32_t web_midi_n, web_midi_last;   /* what went out over MIDI: how many messages, the last one */
static void hal_midi_out(uint32_t status, uint32_t d1, uint32_t d2)
{
    web_midi_n++;
    web_midi_last = status << 16 | d1 << 8 | d2;
}
static uint32_t web_load;                 /* (for the tests) */
static uint32_t hal_load(void) { return web_load; }
static uint32_t web_recorded;             /* (for the tests: as if a computer recorded over USB) */
static int hal_recorded(void) { return web_recorded != 0u; }
static void hal_record_stat(uint32_t v[9]) { memset(v, 0, 9u * sizeof v[0]); }
static void hal_present(const uint16_t *f)
{
    uint32_t i;
    for (i = 0; i < SCR_W * SCR_H; i++)
        web_fb[i] = (uint16_t)((f[i] >> 8) | (f[i] << 8));
    web_draws++;
}

#include "../src/orrery.c"

#define RING 4096u
static float ring[RING * 2];
static uint32_t ring_w, ring_r, due, booted, last_tick;

static void web_ms(void)
{
    web_now++;
    due += AUDIO_FS;
    while (due >= 1000u * AUDIO_BLOCK) {
        int32_t o[AUDIO_BLOCK * 2];
        uint32_t k;
        due -= 1000u * AUDIO_BLOCK;
        app_audio(o);
        for (k = 0; k < AUDIO_BLOCK; k++) {
            uint32_t i = (ring_w++ % RING) * 2u;
            ring[i] = (float)o[2u * k] / 8388608.0f;
            ring[i + 1] = (float)o[2u * k + 1u] / 8388608.0f;
        }
    }
    if (booted && web_now - last_tick >= 15u) {
        last_tick = web_now;
        app_tick();
    }
}

#define EXPORT __attribute__((used, visibility("default")))
static float out_l[1024], out_r[1024];
EXPORT float *web_out_l(void) { return out_l; }
EXPORT float *web_out_r(void) { return out_r; }
EXPORT void web_render(uint32_t n)
{
    uint32_t k;
    if (n > 1024u)
        n = 1024u;
    while (ring_w - ring_r < n)
        web_ms();
    for (k = 0; k < n; k++) {
        uint32_t i = (ring_r++ % RING) * 2u;
        out_l[k] = ring[i];
        out_r[k] = ring[i + 1];
    }
}
EXPORT void web_boot(void)
{
    if (!booted) {
        app_init();
        booted = 1;
    }
}
EXPORT void web_buttons(uint32_t labels) { web_in.buttons = labels & ((1u << NB) - 1u); }
EXPORT void web_key_vel(uint32_t k, uint32_t vel) { if (k < NKEYS) web_in.vel[k] = (uint8_t)(vel > 127u ? 127u : vel); }   /* how hard key k is struck from now on (0: 100) */
EXPORT void web_test_touch(uint32_t k, uint32_t v, uint32_t how) { if (how == 2u) touch_probe(k, v & 1023u, v >> 10); else touch_sample(k, v, how); }   /* a reading: 0 plain, 1 driven, 2 the top row's (bit 10: pressed) */
EXPORT void web_test_touch_init(void) { touch_init(); }
EXPORT uint32_t web_test_touch_drive(uint32_t k) { return (uint32_t)touch_drive(k); }
EXPORT uint32_t web_test_strength(uint32_t k, uint32_t late) { return touch_strength(k, (int)late); }
EXPORT void web_test_touch_forget(uint32_t k) { touch_forget(k); }
EXPORT void web_test_touch_note(uint32_t k, uint32_t vel) { touch_note(k, vel, 0); }   /* the press is over being read: the key learns from it */
EXPORT uint32_t web_test_touch_firm(uint32_t k) { return k < TOUCH_TOP0 ? touch_firm(k) : 0u; }
EXPORT void web_test_feel(uint32_t f) { touch_set_feel(f); }   /* the TOUCH setting */
EXPORT uint32_t web_test_feel_is(void) { return touch_feel; }
EXPORT uint32_t web_test_keys_kept(void) { return keys.writes | keys.erases << 16; }   /* what the keys learnt: pages written, the sector erased */
EXPORT void web_test_keys_fail(uint32_t on) { web_keys_fail = on; }
EXPORT uint32_t web_test_pressure(uint32_t k, uint32_t ms, uint32_t held) { return touch_pressure(k, ms, (int)held); }
EXPORT void web_key_press(uint32_t k, uint32_t p) { if (k < NKEYS) web_in.press[k] = (uint8_t)(p > 127u ? 127u : p); }   /* how hard key k is leant on from now on */
EXPORT uint32_t web_test_lean(uint32_t note) { return note > 127u ? syn.press_all : syn.press[note]; }
EXPORT int32_t web_test_lean_pitch(int32_t lv, int32_t lean, uint32_t depth) { return syn_lean_pitch(lv, lean, depth); }
EXPORT uint32_t web_test_step_vel(uint32_t i) { return step_vel(seq_step(play.pattern, i)); }
EXPORT void web_keys(uint32_t mask) { web_in.keys = mask & ((1u << NKEYS) - 1u); }
EXPORT void web_enc(uint32_t role, int32_t n) { if (role < NE) web_in.enc[role] += n; }
EXPORT void web_master(uint32_t v) { web_in.master = v > 1023u ? 1023u : v; }
EXPORT uint32_t web_midi(uint32_t status, uint32_t d1, uint32_t d2)   /* MIDI in through the page */
{
    app_midi(status, d1, d2);
    return 1;
}
static uint8_t web_sx_out[200];
static uint32_t web_sx_out_n;
static void hal_sysex_out(const uint8_t *p, uint32_t n) { web_sx_out_n = n > 200u ? 200u : n; memcpy(web_sx_out, p, web_sx_out_n); }
static uint8_t web_sx[640];               /* a SysEx message from the page or a test: its bytes between F0 and F7 */
EXPORT uint8_t *web_sysex_buf(void) { return web_sx; }
EXPORT uint8_t *web_sysex_reply(void) { return web_sx_out; }   /* the last answer, and its length (then forgotten) */
EXPORT uint32_t web_sysex_reply_n(void) { uint32_t n = web_sx_out_n; web_sx_out_n = 0; return n; }
EXPORT void web_sysex(uint32_t n) { if (n <= sizeof web_sx) app_sysex(web_sx, n); }
EXPORT uint16_t *web_screen(void) { return web_fb; }
EXPORT uint32_t web_screen_draws(void) { return web_draws; }
EXPORT uint32_t web_now_ms(void) { return web_now; }
EXPORT uint32_t web_sample_rate(void) { return AUDIO_FS; }
EXPORT uint32_t web_playing(void) { return 0; }
/* for the tests: the selected operator's envelope dot (stage << 8 | progress) */
EXPORT uint32_t web_test_env(void) { return (uint32_t)syn.op_stage[5u - app.op] << 8 | syn.op_prog[5u - app.op]; }
/* for the tests: MIDI out (the count of messages, the last one) */
EXPORT uint32_t web_test_midi_count(void) { return web_midi_n; }
EXPORT uint32_t web_test_midi_last(void) { return web_midi_last; }
/* for the tests: the battery as the device would report it */
EXPORT void web_test_battery(uint32_t level, uint32_t usb) { web_in.battery = level > 3u ? 3u : level; web_in.usb_power = usb != 0u; }
/* for the tests: a computer records over USB */
EXPORT void web_test_recorded(uint32_t on) { web_recorded = on; }
/* for the tests: how busy the sound is, in percent */
EXPORT void web_test_load(uint32_t pct) { web_load = pct; }
/* for the tests: what moves by itself on the screen stands still, so that two screens can be compared */
EXPORT void web_test_still(uint32_t on) { app.still = (uint8_t)on; }
/* for the tests: the player (mode, playing, the step, the arpeggiator's keys, recording, the cursor) */
EXPORT uint32_t web_test_play(void)
{
    return play.mode | (uint32_t)play.playing << 2 | (uint32_t)(play.mode & PM_SEQ ? play.now : play.arp_now) << 4 | (uint32_t)play.nkeys << 12 |
           (uint32_t)(app.rec != 0) << 20 | (uint32_t)(play.hold & 3u) << 21 | (uint32_t)app.cursor << 24;
}
/* where it is (0..255) | the place SAVE points at << 8 | SAVE's question up << 16 | places of yours in use << 17 */
EXPORT uint32_t web_test_slot(void)
{
    uint32_t i, n = 0;
    for (i = STOCK_VOICES; i < NSLOTS; i++)
        n += store.sound[i].used;
    return app.voice | n << 17;       /* (bits 8..16 said where SAVE would go, when it asked: nothing now) */
}
/* the picked operator's envelope: rate k (0..3), level k - 4 (4..7) */
EXPORT uint32_t web_test_eg(uint32_t k) { return op_bytes(app.base, app.op)[(k < 4u ? FP_R1 : FP_L1 - 4u) + k % 8u]; }
/* place i's effects: which are on | effect f's value j << 8 (f, j from k = f * 3 + j) */
EXPORT uint32_t web_test_fx(uint32_t i, uint32_t k) { return store.sound[i % NSLOTS].fx_on | (uint32_t)store.sound[i % NSLOTS].fx_p[k / 3u % FX_N][k % 3u] << 8; }
/* letter k of place i's name */
EXPORT uint32_t web_test_name(uint32_t i, uint32_t k) { return store.sound[i % NSLOTS].patch[FP_NAME + k % 10u]; }
/* which instrument's look a sound with that name has (-1: the plain one); the name is written to web_sysex_buf */
EXPORT int32_t web_test_look(void) { const look_t *l = look_of(web_sx); return l == &LOOK_PLAIN ? -1 : (int32_t)(l - LOOKS); }
/* the hands' ATTACK, RELEASE and TONE (8 bits each), whether the sound before is being heard, whether SAVE would keep something */
EXPORT uint32_t web_test_shape(void) { return (uint32_t)(uint8_t)app.tone | (uint32_t)(uint8_t)app.attack << 8 | (uint32_t)(uint8_t)app.release << 16 | (uint32_t)app.cmp << 24 | hands_edited() << 25; }
/* the hands' operators that are switched off */
EXPORT uint32_t web_test_oper(void) { return app.op_off; }
/* the hands' picked operator: LEVEL, RATIO, and which it is */
EXPORT uint32_t web_test_op(void) { return op_bytes(app.base, app.op)[FP_OL] | (uint32_t)op_bytes(app.base, app.op)[FP_FC] << 8 | (uint32_t)app.op << 16; }
/* place i's TONE (as kept), or -128 for an empty place */
EXPORT int32_t web_test_tone(uint32_t i) { return store.sound[i % NSLOTS].used ? store.sound[i % NSLOTS].tone : -128; }
EXPORT uint32_t web_test_step(uint32_t i) { return step_n(seq_step(play.pattern, i)); }
/* how many steps the picked track's step i lasts; how many notes track t is sounding now */
EXPORT uint32_t web_test_step_len(uint32_t i) { return step_len(seq_step(play.pattern, i)); }
EXPORT uint32_t web_test_sounding(uint32_t t) { return play.nsound[t % (SEQ_TRACKS + 1u)]; }
EXPORT uint32_t web_test_mute(void) { return play.mute | (uint32_t)play.flip << 8; }   /* the silent tracks, and those waiting for the bar */
EXPORT uint32_t web_test_loop(void) { return play.bars | (uint32_t)play.tempo << 8 | (uint32_t)play.open << 24 | (uint32_t)play.free << 25 | (uint32_t)play.playing << 26 | (uint32_t)!!play.stop << 27; }
EXPORT uint32_t web_test_lpos(void) { return play.lpos; }          /* where the loop is, SEQ_BEAT to a beat */
EXPORT uint32_t web_test_arp_step(void) { return play.step; }      /* how many notes the arpeggiator played since its start */
EXPORT uint32_t web_test_step_note(uint32_t i) { seq_step_t *st = seq_step(play.pattern, i); return step_n(st) ? st->note[0] : 0u; }
EXPORT uint32_t web_test_trate(void) { return play.trate[play.pattern % SEQ_TRACKS]; }
EXPORT uint32_t web_test_gate(void) { return play.seq_gate; }
EXPORT uint32_t web_test_picked(void) { return play.pattern; }
EXPORT uint32_t web_test_rec(void) { return app.rec; }   /* 0 off, 1 REC, 2 STEP */
/* the beat of the loop track t is playing (0 ..), 255: none yet */
EXPORT uint32_t web_test_beat(uint32_t t) { t %= SEQ_TRACKS; return play.tstep[t] ? (play.tstep[t] - 1u) * 4u * play.bars / (play.pat[t].len ? play.pat[t].len : 1u) : 255u; }
/* what the page asks for besides: the flash, and LED levels this firmware does not use */
/* the sound in the hands: its TONE, and which effects are on (from bit 8) */
EXPORT int32_t web_test_hands(void)
{
    uint32_t f, on = 0;
    for (f = 0; f < FX_N; f++)
        on |= (uint32_t)(fx.on[f] != 0) << f;
    return (int32_t)((uint32_t)(uint8_t)app.tone | on << 8);
}
/* ALL's effects: which are on; its picked effect's three values (from bit 8, eight each) */
EXPORT uint32_t web_test_all(void)
{
    uint32_t f, on = 0;
    for (f = 0; f < FX_N; f++)
        on |= (uint32_t)(fx.all_on[f] != 0) << f;
    return on | (uint32_t)fx.all_p[app.fx_sel][0] << 8 | (uint32_t)fx.all_p[app.fx_sel][1] << 16 | (uint32_t)fx.all_p[app.fx_sel][2] << 24;
}
/* whom the FX page is for (0..3 a track, 4 ALL), and the shared effects still running (bits 8..10) */
EXPORT uint32_t web_test_fxfor(void) { return (uint32_t)val_get(V_FXFOR) | (uint32_t)fx.run[0] << 8 | (uint32_t)fx.run[1] << 9 | (uint32_t)fx.run[2] << 10; }
/* the parts: a track (1..4) gets the sound of place i; a note of a part on or off; how many notes of a part sound */
EXPORT void web_test_track(uint32_t part, uint32_t i)
{
    uint8_t p[FP_SIZE];
    memcpy(p, store.sound[i % NSLOTS].patch, sizeof p);
    p[FP_ALG] |= store.sound[i % NSLOTS].fx_on & KIT_FLAG;
    syn_set_track(part, p, 0);
}
/* which of the drums (src/kit.c) pad sound id of the kit in the hands is */
EXPORT uint32_t web_test_drum(uint32_t id) { return kit_drum(part_patch(0), id % KIT_N); }
EXPORT void web_test_part_note(uint32_t part, uint32_t note, uint32_t vel) { uint32_t s = hal_lock(); syn_event_part(part, note, vel); hal_unlock(s); }
/* a track's effects: which are on (bit e), and effect e's three values (the others as usual) */
EXPORT void web_test_track_fx(uint32_t part, uint32_t on, uint32_t e, uint32_t a, uint32_t b, uint32_t c)
{
    uint8_t p[FX_N][3];
    memcpy(p, FX_USUAL, sizeof p);
    p[e % FX_N][0] = (uint8_t)a; p[e % FX_N][1] = (uint8_t)b; p[e % FX_N][2] = (uint8_t)c;
    fx_set_track(part, on, p);
}
/* the keys' effects: which are on (bit e), and effect e's three values (the others as they are) */
EXPORT void web_test_keys_fx(uint32_t on, uint32_t e, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t f;
    for (f = 0; f < FX_N; f++)
        fx.on[f] = (on >> f) & 1u;
    fx.p[e % FX_N][0] = (uint8_t)a; fx.p[e % FX_N][1] = (uint8_t)b; fx.p[e % FX_N][2] = (uint8_t)c;
}
EXPORT uint32_t web_test_part_live(uint32_t part)
{
    uint32_t i, n = 0;
    for (i = 0; i < SYN_VOICES; i++)
        n += syn.v[i].n.live && syn.v[i].part == part;
    return n;
}
EXPORT uint8_t *web_nor(void) { return nor; }
EXPORT uint32_t web_nor_size(void) { return sizeof nor; }
EXPORT void web_nor_erase(void) { memset(nor, 0xFF, sizeof nor); }
EXPORT uint32_t web_flash_writes_count(void) { return web_writes; }
EXPORT void web_test_store_cut(uint32_t sectors) { web_cut = sectors; }
EXPORT uint32_t web_keep_count(void) { return web_keeps + web_erases; }   /* (the page: the flash changed) */
EXPORT void web_test_keep_fail(uint32_t on) { web_keep_fail = on; }
EXPORT uint32_t web_test_erase_loud(void) { return web_erase_loud; }      /* erases while something sounded: must stay 0 */
EXPORT uint32_t web_test_keep_free(void) { return keep_free(); }
static int web_loud(void) { return play.playing || hal_ms() - app.loud_ms < 1000u; }
/* (bit LED_PLAY_GREEN: PLAY's green light; breathing: here, on and off slowly) */
EXPORT uint32_t web_lit_buttons(void) { return web_led_btn | (((web_led_btn >> LED_PLAY_BREATH) & 1u) && (web_now / 450u) % 2u ? 1u << LED_PLAY_GREEN : 0u); }
EXPORT uint32_t web_lit_keys(void) { return web_led_key; }
EXPORT void web_test_cores(uint32_t two) { web_c1 = two != 0u; }
EXPORT uint32_t web_test_shared(void) { return blk.shared; }   /* the tracks the second core took last block (bit t: part t) */
/* the levels under lit: 0 mid buttons, 1 mid keys, 2 glow buttons, 3 glow keys, 4 breathing buttons (for the tests);
 * for the page a breath is the mid level and the glow in turn */
EXPORT uint32_t web_lit_level(uint32_t which)
{
    uint32_t up = (web_now / 450u) % 2u;
    switch (which) {
    case 0: return web_mid_btn | (up ? web_breath_btn : 0u);
    case 1: return web_mid_key;
    case 2: return web_glow_btn | (up ? 0u : web_breath_btn);
    case 3: return web_glow_key;
    default: return web_breath_btn;
    }
}
