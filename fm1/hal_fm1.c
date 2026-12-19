/* SPDX-License-Identifier: MPL-2.0 */
/* The firmware on the M-VAVE FM-1, through felucca-bsp (MPL-2.0). The start-up, the boot guard, the update
 * entry and the screen's commands follow that repository's hardware test (examples/hwtest/hwtest.c,
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments), the audio interrupt its
 * boards/fm1/fm1_audio.h. Runs on one FM-1 (2026-11-24).
 *
 *   screen   the app draws whole frames; only the pieces that changed are sent (lcd_send.h)
 *   panel    buttons and encoders by printed label (the matrix ids: Felucca's panel.c defaults)
 *   audio    ALNK0, two halves of HALF_FRAMES; the interrupt renders the free half, a block at a time
 *   clock    TIMER5 at 10 kHz: the key scan, the milliseconds, USB
 *   store    the flash from STORE_AT, erased and written a sector at a time with the audio silenced
 *   safety   two boots in a row that do not live 2 s end in UBOOT; OCT- and OCT+ held 5 s: UBOOT; the
 *            installer's update over USB-MIDI (ota.c) replaces the firmware like any other */
#include <stdint.h>
#define ORRERY_FREESTANDING 1
#define FELUCCA_CDC 0
#define FELUCCA_UAC 1                     /* a computer or a phone records the FM-1 over the cable (usb.c): what the speaker plays */
#define FELUCCA_UAC_48K 0                 /* at 44.1 kHz only (usb_rate.h makes it even) */
#define FELUCCA_UAC_DEEP 1                /* a block may take all of its time (three tracks and effects: 60 % and more) */
#define FELUCCA_UAC_MIDI_LAST 1           /* macOS 13 to 15 show no audio device otherwise */
#define HALF_FRAMES 128u                  /* (usb.c sizes its ring by it) */
#define FELUCCA_OTA 1                     /* the update entry */
#ifndef FELUCCA_ID
#define FELUCCA_ID "FM-1_1310"            /* the identity the installer sees, == the package's */
#endif
#define FELUCCA_USB_PRODUCT "orrery"     /* the name a computer shows (usb.c) */
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#define FM1_CPU1 1                        /* the second core is built in (felucca-bsp chip/fm1_cpu1.h): src/synth.c hands it tracks */
#define FM1_CPU1_FALLBACK 1               /* a misread, a fault or a late job on it: it is retired, one core until power-off */
#define ORRERY_BUILD 0x01030000u          /* a number of this build: a bar on the second core set by another build is lifted */
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#include "fm1_cpu1.h"
#include "fm1_timer.h"
/* how hard the keys are struck (src/touch.c), by key 0 .. 26: the scan hands it each reading of the two rows that
 * have a converter, asks whether to read a key driven, probes the top row through its LED line, and leaves a held
 * key's column dark while it is read (a lit LED lifts the reading). As fm1-base's device/unity.c */
static void touch_sample(uint32_t k, uint32_t v, uint32_t driven);
static void touch_probe(uint32_t k, uint32_t v, uint32_t pressed);
static int touch_drive(uint32_t k), touch_is_down(uint32_t k);
static uint32_t touch_strength(uint32_t k, int late);
static void touch_forget(uint32_t k);
static void touch_note(uint32_t k, uint32_t vel, uint32_t ms);
static uint32_t touch_pressure(uint32_t k, uint32_t now_ms, int held);
#define TOUCH_EVERY 5u                    /* ms between two looks at the pressure */
#define KEY_AT(col, rowbit) ((uint32_t)FM1_KEYMAP[rowbit][col] - 14u)
#define FM1_INPUT_ANALOG(col, rowbit, v, driven) \
    (FM1_KEYMAP[rowbit][col] >= 14 ? touch_sample(KEY_AT(col, rowbit), (v), (driven)) : (void)0)
#define FM1_INPUT_DRIVE(col, rowbit) (FM1_KEYMAP[rowbit][col] >= 14 && touch_drive(KEY_AT(col, rowbit)))
#define FM1_INPUT_PROBE(col, rowbit, v, pressed) \
    (FM1_KEYMAP[rowbit][col] >= 14 ? touch_probe(KEY_AT(col, rowbit), (v), (pressed)) : (void)0)
#define FM1_INPUT_LED_OK(col, rowbit) (FM1_KEYMAP[rowbit][col] < 14 || !touch_is_down(KEY_AT(col, rowbit)))
#include "fm1_input.h"
#include "fm1_audio.h"
#include "fm1_adc.h"
#include "fm1_lcd_hw.h"
#include "fm1_flash.h"
#include "libc.c"
#include "usb.c"
#include "ota.c"
#include "usb_rate.h"
#include "../src/hal.h"

extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _rt_start[], _rt_end[], _rt_load[];   /* code that runs from RAM: the flash driver */

static volatile struct { uint32_t magic, pending, failed; } guard __attribute__((section(".noinit")));
static uint8_t flash_ok;
static volatile uint32_t audio_late, audio_blocks;

/* ------------------------------------------------------------- clock --- */
void fm1_timer5_irq(void)                 /* 10 kHz: key scan, ms, USB at 2 kHz */
{
    static uint32_t sub, last, acc;
    uint32_t t = fm1_ticks();
    fm1_timer5_ack();
    fm1_input_tick();
    acc += t - last;
    last = t;
    while (acc >= 1000u * FM1_TICKS_PER_US) {
        acc -= 1000u * FM1_TICKS_PER_US;
        fm1_ms++;
    }
    if (++sub == 5u) {
        sub = 0;
        usb_poll();
    }
}
extern void isr_timer5(void);
static uint32_t hal_ms(void) { return fm1_ms; }
static uint32_t hal_lock(void) { return irq_save(); }
static void hal_unlock(uint32_t s) { irq_restore(s); }

/* ------------------------------------------------------------ screen --- */
/* The panel's clock for pictures: 60 MHz / (LCD_BAUD + 1). 4: 12 MHz, the original firmware's. 2: 20 MHz, a frame's
 * bytes out in 0.6 of the time (the panel takes 60 MHz by its data sheet; what the board's wiring takes is tried by eye:
 * a picture with wrong pixels means back to 4) */
#define LCD_BAUD 2u
static uint8_t lcd_small[16];             /* a command's bytes, in RAM for the DMA */

static uint8_t lcd_busy;                  /* a box is on its way out */
static void lcd_sync(void)
{
    if (!lcd_busy)
        return;
    fm1_lcd_wait();
    fm1_lcd_deselect();
    lcd_busy = 0;
}
static void lcd_cmd(uint8_t c, const uint8_t *d, uint32_t n)   /* (after lcd_sync) */
{
    uint32_t i;
    fm1_lcd_send_cmd(c);
    fm1_lcd_wait();
    fm1_lcd_deselect();
    if (!n)
        return;
    if (n > sizeof lcd_small)
        n = sizeof lcd_small;
    for (i = 0; i < n; i++)
        lcd_small[i] = d[i];
    fm1_lcd_send_data(lcd_small, n);
    fm1_lcd_wait();
    fm1_lcd_deselect();
}
static void lcd_start(const void *px, uint32_t bytes) { fm1_lcd_send_data(px, bytes); lcd_busy = 1; }
#include "lcd_send.h"                     /* lcd_box, lcd_frame: what changed goes out */
static void lcd_fill_rows(uint32_t y, uint32_t h, uint16_t rgb)
{
    uint32_t i;
    lcd_sync();
    for (i = 0; i < SCR_W * TILE_H; i++)
        box_px[0][i] = (uint16_t)((rgb >> 8) | (rgb << 8));
    for (i = 0; i < h; i += TILE_H)
        lcd_box(0, y + i, SCR_W, h - i < TILE_H ? h - i : TILE_H, box_px[0]);
    lcd_sync();
    lcd_all = 1;                          /* (hal_present sends everything again) */
}
#include "lcd_seq.h"                      /* LCD_SEQ: the panel's whole setup */
static void lcd_init(void)
{
    uint32_t r;
    fm1_lcd_hw_init();                    /* (12 MHz, the original's clock, while the panel is set up) */
    fm1_delay_ms(50);
    for (r = 0; r < sizeof LCD_SEQ; r += 2u + LCD_SEQ[r + 1u]) {
        if (!LCD_SEQ[r])
            fm1_delay_ms(LCD_SEQ[r + 2u]);
        else
            lcd_cmd(LCD_SEQ[r], LCD_SEQ + r + 2u, LCD_SEQ[r + 1u]);
    }
    fm1_lcd_baud(LCD_BAUD);               /* (the panel is set up at the original's 12 MHz; pictures go faster) */
    lcd_fill_rows(0, SCR_H, 0);
    lcd_cmd(0x29, 0, 0);                  /* DISPON */
}
static void hal_present(const uint16_t *f) { lcd_frame(f); }

/* ------------------------------------------------------------- panel --- */
static const uint8_t BTN_ID[NB] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0, 1};   /* the matrix button a label is */
static const uint8_t ENC_ID[NE] = {0, 1, 6, 2, 3, 4, 5};                            /* the matrix encoder a role is */
static int32_t master_knob = 512 * 16;
static int32_t batt_raw;                  /* the battery's reading (ADC), smoothed; 0: not read yet */
static uint32_t batt_level = 3;
/* the reading as a level: M-VAVE's own three thresholds (531, 561, 591), each with a little slack so that a
 * reading on a threshold does not flicker between two levels */
static void batt_update(int32_t raw)
{
    static const int16_t T[3] = {531, 561, 591};
    if (raw <= 0)
        return;
    batt_raw = batt_raw ? batt_raw + (raw - batt_raw) / 16 : raw;
    while (batt_level < 3u && batt_raw >= T[batt_level] + 4)
        batt_level++;
    while (batt_level > 0u && batt_raw < T[batt_level - 1u] - 4)
        batt_level--;
}
/* While the scan reads the keys the converter is its own: MASTER comes round with it (fm1_an.master); for the
 * battery it pauses, four times a second, for the one conversion */
static void keys_read(int on)
{
    uint32_t t0;
    if (on) {
        int32_t a = fm1_an.con ? -1 : fm1_adc_read(FM1_ADC_MASTER);
        if (a >= 0)
            fm1_an.master = (uint16_t)a;
        fm1_an.drive = fm1_an.probe = 1;
        fm1_an.con = (uint16_t)FM1_ADC_CON(7, 2);
        return;
    }
    fm1_an.con = 0;                       /* (none is started now; the one under way is taken at the next tick) */
    for (t0 = fm1_ticks(); fm1_an.pend && fm1_ticks() - t0 < 1000u * FM1_TICKS_PER_US;)
        ;
}
static int32_t adc_master(void) { return fm1_an.con ? (int32_t)fm1_an.master : fm1_adc_read(FM1_ADC_MASTER); }
static int32_t adc_batt(uint32_t now)
{
    static uint32_t last;
    int32_t b;
    if (now - last < 250u)
        return -1;
    last = now;
    keys_read(0);
    b = fm1_adc_read(FM1_ADC_BATT);
    keys_read(1);
    return b;
}

/* the keys down, and how hard the new ones were struck. The contact closes before the strength is known (the pill
 * is still landing): a new key waits for it here, TOUCH_WAIT at most, so the note starts once, as hard as it was
 * struck. The sound and the scan go on meanwhile (interrupts) */
#define TOUCH_WAIT (16000u * FM1_TICKS_PER_US)   /* (a press that lands in time takes half of it at most) */
static void input_keys(hal_input_t *in)
{
    static uint32_t said;                 /* the keys down at the last call */
    const uint32_t all = (1u << NKEYS) - 1u;
    uint32_t keys = fm1_in.notes & all, fresh = keys & ~said, t0 = fm1_ticks(), k, open;
    for (k = 0; k < NKEYS; k++) {
        in->vel[k] = 0;
        if (!((keys >> k) & 1u) && ((said >> k) & 1u))
            touch_forget(k);
    }
    for (open = fresh; open && fm1_an.con && fm1_ticks() - t0 < TOUCH_WAIT;) {
        uint32_t more = fm1_in.notes & all & ~said & ~fresh;   /* (the rest of a chord, landing meanwhile) */
        fresh |= more;
        open |= more;
        for (k = 0; k < NKEYS; k++)
            if (((open >> k) & 1u) && (in->vel[k] = (uint8_t)touch_strength(k, 0)) != 0u)
                open &= ~(1u << k);
    }
    for (k = 0; k < NKEYS; k++)
        if ((open >> k) & 1u)
            in->vel[k] = (uint8_t)touch_strength(k, 1);
    for (k = 0; k < NKEYS; k++)
        if ((fresh >> k) & 1u)
            touch_note(k, in->vel[k], (fm1_ticks() - t0) / (1000u * FM1_TICKS_PER_US));
    in->keys = said = keys | fresh;
    {                                     /* the pressure on the held keys, every TOUCH_EVERY ms (else as it was) */
        static uint32_t at;
        static uint8_t press[NKEYS];
        uint32_t now = hal_ms();
        if (now - at >= TOUCH_EVERY) {
            at = now;
            for (k = 0; k < NKEYS; k++)
                press[k] = (uint8_t)touch_pressure(k, now, (int)((in->keys >> k) & 1u));
        }
        memcpy(in->press, press, sizeof press);
    }
}

static void hal_input(hal_input_t *in)
{
    uint32_t i, raw = fm1_in.buttons;
    input_keys(in);
    in->buttons = 0;
    for (i = 0; i < NB; i++)
        in->buttons |= ((raw >> BTN_ID[i]) & 1u) << i;
    for (i = 0; i < NE; i++)
        in->enc[i] = fm1_enc_take(ENC_ID[i]);
    in->master = (uint32_t)(master_knob / 16);
    in->battery = batt_level;
    in->usb_power = usb.config && !usb.suspended;   /* (a charger without a computer cannot be told from the battery) */
}
/* where a matrix id's light is: column << 3 | row bit, 0xFF none (looked up once) */
static uint8_t led_at[14 + NKEYS];
static void led_find(void)
{
    uint32_t id, p, r;
    for (id = 0; id < sizeof led_at; id++) {
        led_at[id] = 0xFF;
        for (p = 0; p < FM1_NCOL; p++)
            for (r = 1; r < 5u; r++)
                if (FM1_KEYMAP[r][p] == (int8_t)id)
                    led_at[id] = (uint8_t)(p << 3 | r);
    }
}
static void led_level(uint8_t *level, uint32_t id, uint32_t on)
{
    uint32_t q = led_at[id];
    if (q == 0xFFu)
        return;
    if (on)
        level[q >> 3] |= (uint8_t)(1u << (q & 7u));
    else
        level[q >> 3] &= (uint8_t)~(1u << (q & 7u));
}
static void hal_leds_more(uint32_t mid_buttons, uint32_t mid_keys, uint32_t glow_buttons, uint32_t glow_keys, uint32_t breath_buttons)
{
    uint32_t i;
    for (i = 0; i < NB; i++) {            /* (the mid level sits on the glow; what breathes is in neither: fm1_input.h) */
        uint32_t br = (breath_buttons >> i) & 1u, mid = ((mid_buttons >> i) & 1u) && !br;
        led_level(fm1_led_breath, BTN_ID[i], br);
        led_level(fm1_led_mid, BTN_ID[i], mid);
        led_level(fm1_led_dim, BTN_ID[i], (mid || ((glow_buttons >> i) & 1u)) && !br);
    }
    for (i = 0; i < NKEYS; i++) {
        uint32_t mid = (mid_keys >> i) & 1u;
        led_level(fm1_led_mid, 14u + i, mid);
        led_level(fm1_led_dim, 14u + i, mid || ((glow_keys >> i) & 1u));
    }
}
static void hal_leds(uint32_t buttons, uint32_t keys)
{
    uint32_t i;
    for (i = 0; i < NB; i++)
        fm1_led_key(BTN_ID[i], (buttons >> i) & 1u);
    /* PLAY's second, green light is not in the key matrix (no key there): column 8, row bit 1 (Felucca's
     * ui_input.c LED_PLAY_GREEN). The one the matrix has under PLAY is red */
    if ((buttons >> LED_PLAY_GREEN) & 1u)
        fm1_led[8] |= 2u;
    else
        fm1_led[8] &= (uint8_t)~2u;
    if ((buttons >> LED_PLAY_BREATH) & 1u)        /* (an LED lit does not breathe: the two are never asked for together) */
        fm1_led_breath[8] |= 2u;
    else
        fm1_led_breath[8] &= (uint8_t)~2u;
    for (i = 0; i < NKEYS; i++)
        fm1_led_key(14u + i, (keys >> i) & 1u);
}

/* ------------------------------------------------------------- audio --- */
static volatile uint32_t load_avg_q4, load_peak, load_peak_ms;   /* percent of a half buffer's time the render took */
static int hal_recorded(void) { return uac.alt && uac.flowing && usb.config; }
static uint32_t hal_load(void);
static void hal_record_stat(uint32_t v[9])
{
    v[0] = uac.pkts; v[1] = uac.missed; v[2] = uac.underruns; v[3] = uac.overruns; v[4] = uac.fill_lo; v[5] = uac.fill_hi;
    v[6] = ur.more / 4295u; v[7] = hal_load(); v[8] = audio_late;
}
static uint32_t hal_load(void) { return ((load_avg_q4 + 8u) / 16u > 255u ? 255u : (load_avg_q4 + 8u) / 16u) | (load_peak > 255u ? 255u : load_peak) << 8; }
static void hal_sysex_out(const uint8_t *p, uint32_t n)   /* (dropped with no host) */
{
    static uint8_t w[202];
    uint32_t i;
    if (n > 200u)
        return;
    w[0] = 0xF0;
    for (i = 0; i < n; i++)
        w[1 + i] = p[i] & 127u;
    w[1 + n] = 0xF7;
    ota_wire_send(w, n + 2u);
}
static void hal_midi_out(uint32_t status, uint32_t d1, uint32_t d2)
{
    midi_out_event((status >> 4) | status << 8 | (d1 & 127u) << 16 | (d2 & 127u) << 24);   /* (dropped with no host) */
}
#define HALF_WORDS (HALF_FRAMES * 2u)
static int32_t abuf[2u * HALF_WORDS] __attribute__((aligned(4)));
static void app_audio(int32_t *out);
#define RATE_TGT UA_PRIME                 /* frames in usb.c's ring when a half starts to render: the middle of its band */
_Static_assert(HALF_FRAMES == 128u, "usb_rate_fill counts on it");
#define RATE_FAR 60                       /* this far off, usb.c's packets help with a frame more or less each */
static void record_start(void)            /* before a half is rendered */
{
    uint32_t went = uac.go;
    int32_t off;
    uac_render_start();
    if (!uac.feed)
        return;
    if (!went) {
        usb_rate_start();
        return;
    }
    off = (int32_t)uac.fill_min - (int32_t)RATE_TGT;
    usb_rate_fill(off);
    if (off > -RATE_FAR && off < RATE_FAR)
        uac.fill_min = RATE_TGT;          /* (its packets then keep to 44.1 a millisecond, the computer's) */
}
static void record_block(const int32_t *o)
{
    static int32_t even[2u * AUDIO_BLOCK];
    if (uac.feed)
        uac_tap(even, usb_rate_run(o, AUDIO_BLOCK, even));
}
void fm1_alnk0_irq(void)                  /* via isr_alnk0 (fm1_isr.S) */
{
    uint8_t p = fm1_audio_pending();
    fm1_audio_ack_aux(p);
    if (p & FM1_AUDIO_HALF) {
        uint32_t half = fm1_audio_free_half(), b, i, t0 = fm1_ticks(), pct;
        int32_t *o = &abuf[half * HALF_WORDS];
        record_start();
        for (b = 0; b < HALF_FRAMES; b += AUDIO_BLOCK) {
            app_audio(o + 2u * b);
            record_block(o + 2u * b);   /* (all 16 bits of it: before the 6 dB) */
        }
        for (i = 0; i < HALF_WORDS; i++)
            o[i] >>= 1;                   /* 24 bits with 6 dB to spare, as Felucca sends them */
        fm1_audio_ack_half();
        if (fm1_audio_free_half() != half)
            audio_late++;                 /* the DMA moved on while we rendered */
        /* the load: the ticks this took (TIMER5 nested in it included) of the half's 2.9 ms */
        pct = (fm1_ticks() - t0) / ((HALF_FRAMES * 1000000u / AUDIO_FS) * FM1_TICKS_PER_US / 100u);
        load_avg_q4 += pct - load_avg_q4 / 16u;
        if (pct >= load_peak || fm1_ms - load_peak_ms > 2000u) {
            load_peak = pct;
            load_peak_ms = fm1_ms;
        }
        audio_blocks++;
    }
}
extern void isr_alnk0(void);
static void audio_start(void)
{
    uint32_t i;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
    fm1_audio_init(abuf, HALF_WORDS, isr_alnk0, 3);
}
static void audio_silence(void)           /* IRQs off: the DMA would loop what is in the buffer */
{
    uint32_t i;
    for (i = 0; i < 2u * HALF_WORDS; i++)
        abuf[i] = 0;
}

/* ------------------------------------------------------------- store --- */
#define STORE_AT FL_DATA_LO               /* 0x97000: a firmware's own data (fm1_flash.h) */
#define KEYS_AT 0xC7000u                  /* what the keys have learnt: the sector under what keeps itself (below) */
static int fl_read_safe(uint32_t off, void *p, uint32_t n)   /* 256-byte windows with interrupts off */
{
    uint8_t *d = p;
    while (n) {
        uint32_t k = n > 256u ? 256u : n, f = irq_save();
        int rc = FL_FAR(fl_read_ram)(off, d, k);
        irq_restore(f);
        if (rc)
            return rc;
        off += k;
        d += k;
        n -= k;
    }
    return 0;
}
static int hal_store_read(void *dst, uint32_t from, uint32_t n)
{
    if (!flash_ok || !FL_IN(STORE_AT + from, n, FL_DATA_LO, FL_DATA_HI))
        return -1;
    return fl_read_safe(STORE_AT + from, dst, n);
}
static int hal_store_write(const void *base, uint32_t total, uint32_t from, uint32_t n)
{
    uint32_t s, took, f;
    if (!flash_ok || !FL_IN(STORE_AT, total, FL_DATA_LO, KEYS_AT) || from > total || n > total - from)
        return -1;
    for (s = from / 0x1000u; s * 0x1000u < from + n; s++) {   /* the sectors the change touches, each as a whole */
        uint32_t off = s * 0x1000u, k = total - off < 0x1000u ? total - off : 0x1000u;
        int rc;
        fm1_wdt_feed();
        f = irq_save();
        audio_silence();
        rc = FL_FAR(fl_erase4k_ram)(STORE_AT + off, &took);
        irq_restore(f);
        if (!rc)
            rc = fl_write(STORE_AT + off, (const uint8_t *)base + off, k);
        if (rc)
            return rc;
    }
    return 0;
}

/* what keeps itself (src/keep.c): above the store, below 0xDC000 (others keep presets there). A page is written
 * with the interrupts off, right after the sound's: that leaves the most time until the next block is due. It takes
 * the chip 1.7 to 2 of a block's 2.9 ms, and a quarter of a page as long as a whole one (measured), so: whole ones */
#define KEEP_AT 0xC8000u
_Static_assert(FL_IN(KEEP_AT, KEEP_SIZE, FL_DATA_LO, 0xDC000u), "the kept loop lies in a firmware's own data");
static int hal_keep_read(void *dst, uint32_t off, uint32_t n)
{
    if (!flash_ok || !FL_IN(off, n, 0u, KEEP_SIZE))
        return -1;
    return fl_read_safe(KEEP_AT + off, dst, n);
}
static void audio_turn(void)              /* until the sound has made its next block */
{
    uint32_t n = audio_blocks, t0 = fm1_ticks();
    while (audio_blocks == n && fm1_ticks() - t0 < 4000u * FM1_TICKS_PER_US)
        ;
}
static int hal_keep_prog(uint32_t off, const uint8_t *src)
{
    uint32_t took, f, t0, late = audio_late, us;
    int rc;
    if (!flash_ok || (off & 255u) || !FL_IN(off, 256u, 0u, KEEP_SIZE))
        return -1;
    audio_turn();
    f = irq_save();
    t0 = fm1_ticks();
    rc = FL_FAR(fl_prog_ram)(KEEP_AT + off, src, 256u, &took);
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    irq_restore(f);
    if (us > keep_stat[1])
        keep_stat[1] = us;
    keep_stat[0]++;
    audio_turn();                         /* (a block late because of it shows in the next one) */
    keep_stat[2] += audio_late - late;
    return rc;
}
static int hal_keep_erase(uint32_t off)
{
    uint32_t took, f;
    int rc;
    if (!flash_ok || (off & 0xFFFu) || !FL_IN(off, 0x1000u, 0u, KEEP_SIZE))
        return -1;
    fm1_wdt_feed();
    f = irq_save();
    audio_silence();
    fm1__led_lines(0);                    /* (the scan stands still: no column left bright) */
    rc = FL_FAR(fl_erase4k_ram)(KEEP_AT + off, &took);
    irq_restore(f);
    keep_stat[3]++;
    return rc;
}

/* what the keys have learnt: a sector between the store and what keeps itself, written and erased the same way */
_Static_assert(FL_IN(KEYS_AT, KEYS_SIZE, FL_DATA_LO, KEEP_AT), "the keys' sector lies under the kept loop");
static int hal_keys_read(void *dst, uint32_t off, uint32_t n)
{
    if (!flash_ok || !FL_IN(off, n, 0u, KEYS_SIZE))
        return -1;
    return fl_read_safe(KEYS_AT + off, dst, n);
}
static int hal_keys_prog(uint32_t off, const uint8_t *src)
{
    uint32_t took, f;
    int rc;
    if (!flash_ok || (off & 255u) || !FL_IN(off, 256u, 0u, KEYS_SIZE))
        return -1;
    audio_turn();
    f = irq_save();
    rc = FL_FAR(fl_prog_ram)(KEYS_AT + off, src, 256u, &took);
    irq_restore(f);
    return rc;
}
static int hal_keys_erase(void)
{
    uint32_t took, f;
    int rc;
    if (!flash_ok)
        return -1;
    fm1_wdt_feed();
    f = irq_save();
    audio_silence();
    fm1__led_lines(0);                    /* (the scan stands still: no column left bright) */
    rc = FL_FAR(fl_erase4k_ram)(KEYS_AT, &took);
    irq_restore(f);
    return rc;
}

/* ------------------------------------------------------------ update --- */
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void ota_idle(void) { fm1_wdt_feed(); }
static int ota_in_area(uint32_t off, uint32_t n) { return FL_IN(off, n, OTA_AREA, OTA_AREA + OTA_AREA_LEN); }
static int ota_erase(uint32_t off)
{
    uint32_t took;
    if (!ota_in_area(off, 0x1000u) || (off & 0xFFFu))
        return -8;
    return fl_erase4k(off, &took);
}
static int ota_prog(uint32_t off, const void *p, uint32_t n)
{
    if (!ota_in_area(off, n))
        return -8;
    return fl_write(off, p, n);
}
static int ota_fread(uint32_t off, void *p, uint32_t n) { return fl_read_safe(off, p, n); }
static void ota_show(uint32_t step, int32_t code)   /* the steps as a bar across the middle; red on a failure */
{
    static uint8_t cleared;
    if (!cleared) {
        cleared = 1;
        lcd_fill_rows(0, SCR_H, 0);
    }
    lcd_fill_rows(112, 16, 0x2104);
    if (step < 9u) {
        uint32_t i, w = step * (SCR_W / 8u);
        lcd_sync();
        for (i = 0; i < SCR_W * TILE_H; i++)
            box_px[0][i] = i % SCR_W < w ? 0xFFFF : 0x0421;       /* (0x2104 swapped) */
        for (i = 112; i < 128u; i += TILE_H)
            lcd_box(0, i, SCR_W, TILE_H, box_px[0]);
        lcd_sync();
    } else {
        lcd_fill_rows(112, 16, code == 1 ? 0x07E0 : 0xF800);
    }
}
static void ota_commit(const uint8_t *parm)
{
    guard.pending = 0;                    /* an intentional reset, not a failed boot */
    guard.failed = 0;
    usb_detach();
    fm1_delay_ms(30);
    fm1_enter_update(parm);
}

/* a fault: the sound off, a red screen, then reset */
static void fm1_fault(const fm1_crash_t *c)
{
    (void)c;
    fm1_audio_stop();
    lcd_fill_rows(0, SCR_H, 0xF800);
    fm1_delay_ms(1500);
    fm1_reboot();
}

static void to_uboot(void)                /* the chip's own update mode: the way back to any firmware */
{
    fm1_audio_stop();
    lcd_fill_rows(0, SCR_H, 0);
    lcd_fill_rows(112, 16, 0x001F);
    usb_detach();
    fm1_delay_ms(30);
    guard.pending = 0;
    guard.failed = 0;
    fm1_enter_uboot();
}

/* the second core (hal.h): the worker of felucca-bsp's fm1_cpu1.h. Off (it did not start, or it was retired): the
 * caller does everything, as with one core */
static int hal_c1_on(void) { return fm1_cpu1_on; }
static int hal_c1_run(void (*fn)(uint32_t), uint32_t arg) { return fm1_cpu1_run(fn, arg); }
static int hal_c1_wait(void) { return fm1_cpu1_wait(); }

#include "../src/orrery.c"
_Static_assert(sizeof store <= KEYS_AT - STORE_AT, "the store ends under the keys' sector");

/* notes, program change and bank select from a computer or a keyboard over USB-MIDI */
static void midi_poll(void)
{
    while (mi_r != mi_w) {
        uint32_t pkt = midi_in_q[mi_r % MQ];
        mi_r++;
        app_midi((pkt >> 8) & 0xFFu, (pkt >> 16) & 127u, (pkt >> 24) & 127u);
    }
    midi_in_overflow = 0;
}

static void app_main(void)
{
    uint32_t last_tick = 0, last_adc = 0, both_t0 = 0, healthy = 0, f;
    f = irq_save();
    {                                     /* the two 1 MiB parts FM-1s have (newer units: UC25HQ80), as Felucca 1.8.2+ */
        uint32_t id = FL_FAR(fl_jedec_ram)();
        flash_ok = id == 0x856014u || id == 0xB36014u;
    }
    irq_restore(f);
    if (flash_ok)
        ota_boot_cleanup();               /* what an interrupted update left behind */
    lcd_init();
    fm1_input_init();
    led_find();
    fm1_led_dim_level(0);
    fm1_adc_init();
    (void)fm1_adc_read(FM1_ADC_MASTER);
    {
        int32_t a = fm1_adc_read(FM1_ADC_MASTER);
        if (a >= 0)
            master_knob = a * 16;
    }
    {                                     /* the battery as it stands, before the first frame */
        int32_t b = fm1_adc_read(FM1_ADC_BATT);
        batt_level = b >= 591 ? 3u : b >= 561 ? 2u : b >= 531 ? 1u : b > 0 ? 0u : 3u;
        batt_update(b);
    }
    app_init();
    syn.master = (uint32_t)(master_knob / 16);
    /* the second core, at power-on, before the audio and the timers run (started later it never reaches its
     * entry: Melodee's and X0X's finding), interrupts still off. Not after a failed start: one core then. No
     * answer, or a bar from a failure before (until power-off): one core, and everything works as before */
    fm1_cpu1_bar_build(ORRERY_BUILD);
    if (!guard.failed)
        fm1_cpu1_start();
    audio_start();
    usb_start();
    touch_init();
    keys_read(1);                         /* from the first tick on */
    fm1_timer5_start(isr_timer5, 4);
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    fm1_lcd_backlight(1);
    for (;;) {
        uint32_t now = fm1_ms;
        fm1_wdt_feed();
        usb_retry(now);
        if (usb.uboot_req)                /* the SysEx soft key */
            to_uboot();
        {                                 /* sounds from a computer: ours by their first bytes, the rest is the installer's */
            const uint8_t *sp;
            uint32_t sn;
            if (ota_frame_get(&sp, &sn) && sn >= 4u && sp[0] == 0x7Du && sp[1] == 'o' && sp[2] == 'r' && sp[3] == 'b') {
                app_sysex(sp, sn);
                ota_frame_done();
            }
        }
        ota_service();                    /* the installer's handshake */
        if (usb.ota_req) {                /* and its update: commits and resets, or comes back */
            usb.ota_req = 0;
            if (flash_ok) {
                keys_read(0);
                fm1_audio_stop();
                ota_session();
                audio_start();
                keys_read(1);
            }
            lcd_fill_rows(0, SCR_H, 0);
        }
        if (!healthy && now > 2000u) {    /* it runs: the next boot is not a loop */
            healthy = 1;
            guard.pending = 0;
            guard.failed = 0;
        }
        if ((fm1_in.buttons & 3u) != 3u)  /* OCT- and OCT+ (matrix buttons 0 and 1) held 5 s: UBOOT */
            both_t0 = now;
        else if (now - both_t0 > 5000u)
            to_uboot();
        midi_poll();
        if (now - last_adc >= 40u) {
            int32_t a = adc_master();
            last_adc = now;
            if (a >= 0)
                master_knob += (a * 16 - master_knob) / 4;
            batt_update(adc_batt(now));
        }
        if (now - last_tick >= 15u) {
            last_tick = now;
            app_tick();
        }
    }
}

void fm1_cstart(void)
{
    uint32_t *s, *d;
    fm1_cpu1_stop();                      /* (after Jangada, X0X: a second core still running from before this reset
                                           * would read the RAM cleared below) */
    fm1_time_init();
    fm1_wdt_arm(0x0D);
    if (guard.magic != 0x4F524231u || guard.pending > 1u || guard.failed > 1u) {
        guard.magic = 0x4F524231u;
        guard.failed = 0;
        guard.pending = 0;
    }
    if (guard.pending)
        guard.failed++;
    guard.pending = 1;
    if (guard.failed >= 2u) {
        guard.failed = 0;
        guard.pending = 0;
        fm1_enter_uboot();
    }
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++)
        *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++)
        *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++)
        *d = *s;
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    app_main();
    for (;;)
        ;
}
